#include "youtube.h"
#include "json_path.h"
#include "playlist.h"
#include "util.h"
#include <objbase.h>
#include <urlmon.h>
#include <wctype.h>

extern "C" {
#include <libavformat/avformat.h>
}

namespace {

const DWORD kYtDlpTimeout = 60000;  // ms
const wchar_t kYtDlpDownloadUrl[] = L"https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe";

std::wstring Lower(std::wstring s)
{
    for (wchar_t& c : s) c = (wchar_t)towlower(c);
    return s;
}

// Hote et chemin d'un lien, sans "https://" ni "www." : "youtube.com", "/watch?v=..."
bool SplitUrl(const std::wstring& url, std::wstring& host, std::wstring& rest)
{
    std::wstring u = url;
    size_t scheme = u.find(L"://");
    if (scheme != std::wstring::npos) u = u.substr(scheme + 3);
    size_t slash = u.find_first_of(L"/?#");
    host = Lower(u.substr(0, slash));
    rest = slash == std::wstring::npos ? std::wstring() : u.substr(slash);
    static const wchar_t* const kPrefixes[] = {L"www.", L"m.", L"music."};
    for (const wchar_t* p : kPrefixes)
        if (host.compare(0, wcslen(p), p) == 0) host = host.substr(wcslen(p));
    return !host.empty();
}

bool IsVideoId(const std::wstring& id)
{
    if (id.size() != 11) return false;
    for (wchar_t c : id)
        if (!iswalnum(c) && c != L'-' && c != L'_') return false;
    return true;
}

// Identifiant de 11 caracteres de la video, vide si le lien n'en contient pas.
std::wstring VideoId(const std::wstring& url)
{
    std::wstring host, rest;
    if (!SplitUrl(url, host, rest)) return {};
    std::wstring id;
    if (host == L"youtu.be") {
        if (rest.size() > 1) id = rest.substr(1, rest.find_first_of(L"/?#&", 1) - 1);
    } else {
        size_t v = rest.find(L"v=");
        if (rest.compare(0, 6, L"/watch") == 0 && v != std::wstring::npos &&
            (rest[v - 1] == L'?' || rest[v - 1] == L'&')) {
            id = rest.substr(v + 2, 11);
        } else {
            static const wchar_t* const kPaths[] = {L"/live/", L"/shorts/", L"/embed/"};
            for (const wchar_t* p : kPaths)
                if (rest.compare(0, wcslen(p), p) == 0) id = rest.substr(wcslen(p), 11);
        }
    }
    return IsVideoId(id) ? id : std::wstring();
}

int NoInterrupt(void*) { return 0; }

// Execute yt-dlp et recupere sa sortie (stdout et stderr). Faux si stopEvent ou delai depasse.
bool RunYtDlp(const std::wstring& args, HANDLE stopEvent, std::string& output, std::wstring& error)
{
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 1 << 16)) {
        error = L"yt-dlp n'a pas pu être lancé";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = {};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = writePipe;
    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + YtDlpPath() + L"\" " + args;
    BOOL started = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                  ExeDir().c_str(), &si, &pi);
    CloseHandle(writePipe);
    if (!started) {
        CloseHandle(readPipe);
        error = L"yt-dlp n'a pas pu être lancé";
        return false;
    }

    auto drain = [&]() {
        DWORD avail = 0;
        while (PeekNamedPipe(readPipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
            char buf[4096];
            DWORD got = 0;
            if (!ReadFile(readPipe, buf, avail < sizeof buf ? avail : sizeof buf, &got, nullptr) || !got) break;
            output.append(buf, got);
        }
    };
    bool ok = false;
    DWORD start = GetTickCount();
    HANDLE waits[2] = {pi.hProcess, stopEvent};
    for (;;) {
        DWORD r = WaitForMultipleObjects(stopEvent ? 2 : 1, waits, FALSE, 100);
        drain();
        if (r == WAIT_OBJECT_0) {
            ok = true;
            break;
        }
        if (r == WAIT_OBJECT_0 + 1) break;  // arret demande
        if (GetTickCount() - start > kYtDlpTimeout) {
            error = L"yt-dlp ne répond pas";
            break;
        }
    }
    if (!ok) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(readPipe);
    return ok;
}

struct TitleJob {
    HWND notify;
    UINT msg;
    YouTubeTitle* result;
};

DWORD WINAPI FetchTitleThread(void* p)
{
    TitleJob* job = static_cast<TitleJob*>(p);
    avformat_network_init();
    std::string body, title;
    std::string url = WideToUtf8(L"https://www.youtube.com/oembed?format=json&url=" + UrlEncode(job->result->url));
    if (ReadUrlText(url, NoInterrupt, nullptr, body) && JsonGet(body, "title", title))
        job->result->title = Utf8ToWide(title);
    if (!PostMessageW(job->notify, job->msg, 0, (LPARAM)job->result)) delete job->result;
    delete job;
    return 0;
}

struct DownloadJob {
    HWND notify;
    UINT msg;
};

// Un vrai exe Windows d'au moins 1 Mo (yt-dlp.exe en fait une quinzaine).
bool LooksLikeExe(const std::wstring& path)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char mz[2] = {};
    DWORD got = 0;
    bool ok = GetFileSize(f, nullptr) > (1u << 20) && ReadFile(f, mz, 2, &got, nullptr) && got == 2 &&
              mz[0] == 'M' && mz[1] == 'Z';
    CloseHandle(f);
    return ok;
}

DWORD WINAPI DownloadThread(void* p)
{
    DownloadJob* job = static_cast<DownloadJob*>(p);
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    std::wstring part = YtDlpPath() + L".part";
    DeleteFileW(part.c_str());
    bool ok = SUCCEEDED(URLDownloadToFileW(nullptr, kYtDlpDownloadUrl, part.c_str(), 0, nullptr)) &&
              LooksLikeExe(part) && MoveFileExW(part.c_str(), YtDlpPath().c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(part.c_str());
    CoUninitialize();
    YtDlpDownload* result = new YtDlpDownload{ok};
    if (!PostMessageW(job->notify, job->msg, 0, (LPARAM)result)) delete result;
    delete job;
    return 0;
}

void StartThread(LPTHREAD_START_ROUTINE fn, void* arg)
{
    HANDLE h = CreateThread(nullptr, 0, fn, arg, 0, nullptr);
    if (h) CloseHandle(h);
}

}  // namespace

bool IsYouTubeUrl(const std::wstring& url)
{
    std::wstring host, rest;
    if (url.find(L' ') != std::wstring::npos || !SplitUrl(url, host, rest)) return false;
    return host == L"youtube.com" || host == L"youtu.be" || host == L"youtube-nocookie.com";
}

std::wstring CanonicalYouTubeUrl(const std::wstring& url)
{
    std::wstring id = VideoId(url);
    return id.empty() ? url : L"https://www.youtube.com/watch?v=" + id;
}

std::wstring YtDlpPath() { return ExeDir() + L"yt-dlp.exe"; }

bool HasYtDlp() { return GetFileAttributesW(YtDlpPath().c_str()) != INVALID_FILE_ATTRIBUTES; }

bool ResolveYouTube(const std::string& url, HANDLE stopEvent, std::string& streamUrl, std::string& title,
                    std::wstring& error)
{
    if (!HasYtDlp()) {
        error = L"yt-dlp.exe introuvable à côté de MicroRadio.exe";
        return false;
    }
    if (url.find('"') != std::string::npos) {
        error = L"lien YouTube invalide";
        return false;
    }
    // Meilleur flux audio seul ; pour un direct sans flux audio seul, le 93 (360p, son 128k),
    // sinon n'importe lequel. fulltitle : titre sans la date ajoutee aux directs.
    std::wstring args = L"--no-playlist --no-warnings --encoding utf-8 -f \"ba/93/b\" "
                        L"--print fulltitle --print urls -- \"" + Utf8ToWide(url) + L"\"";
    std::string output;
    if (!RunYtDlp(args, stopEvent, output, error)) return false;

    streamUrl.clear();
    title.clear();
    std::string ytError;
    size_t pos = 0;
    while (pos < output.size()) {
        size_t end = output.find('\n', pos);
        if (end == std::string::npos) end = output.size();
        std::string line = output.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty()) continue;
        if (line.compare(0, 7, "ERROR: ") == 0) {
            if (ytError.empty()) ytError = line.substr(7);
        } else if (line.compare(0, 8, "https://") == 0 || line.compare(0, 7, "http://") == 0) {
            streamUrl = line;
        } else if (title.empty() && line.compare(0, 8, "WARNING:") != 0) {
            title = line;
        }
    }
    if (streamUrl.empty()) {
        // ex. "[youtube] abc: Video unavailable" : on garde la fin, plus parlante
        size_t colon = ytError.rfind(": ");
        if (colon != std::string::npos) ytError = ytError.substr(colon + 2);
        error = ytError.empty() ? std::wstring(L"yt-dlp n'a pas trouvé de flux audio")
                                : L"yt-dlp : " + Utf8ToWide(ytError.substr(0, 100));
        return false;
    }
    return true;
}

void FetchYouTubeTitle(HWND notify, UINT msg, const std::wstring& url)
{
    StartThread(FetchTitleThread, new TitleJob{notify, msg, new YouTubeTitle{CanonicalYouTubeUrl(url), {}}});
}

void DownloadYtDlp(HWND notify, UINT msg)
{
    StartThread(DownloadThread, new DownloadJob{notify, msg});
}
