#include "youtube.h"
#include "json_path.h"
#include "playlist.h"
#include "util.h"
#include <bcrypt.h>
#include <wctype.h>
#include <atomic>
#include <vector>

extern "C" {
#include <libavformat/avformat.h>
}

namespace {

const DWORD kYtDlpTimeout = 60000;  // ms
const char kYtDlpDownloadUrl[] = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe";
const long long kYtDlpMaxSize = 200ll << 20;  // yt-dlp.exe fait environ 20 Mo
const char kYtDlpSumsUrl[] = "https://github.com/yt-dlp/yt-dlp/releases/latest/download/SHA2-256SUMS";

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

// yt-dlp.exe se decompresse dans un dossier temporaire a chaque lancement (_MEIxxxx). On
// le place ici, a cote de l'exe, plutot que dans le %TEMP% de Windows, ou il resterait si
// yt-dlp etait interrompu.
std::wstring YtDlpTempRoot() { return ExeDir() + L"MicroRadio.tmp"; }

// Supprime un dossier et son contenu (sans suivre les liens et jonctions).
void DeleteTree(const std::wstring& dir)
{
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!wcscmp(fd.cFileName, L".") || !wcscmp(fd.cFileName, L"..")) continue;
            std::wstring path = dir + L"\\" + fd.cFileName;
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
                DeleteTree(path);
            } else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                RemoveDirectoryW(path.c_str());
            } else {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(path.c_str());
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(dir.c_str());
}

// Environnement du processus avec TEMP et TMP remplaces par dir.
std::wstring EnvironmentWithTemp(const std::wstring& dir)
{
    std::wstring env;
    bool temp = false, tmp = false;
    wchar_t* block = GetEnvironmentStringsW();
    for (const wchar_t* p = block; p && *p; p += wcslen(p) + 1) {
        if (_wcsnicmp(p, L"TEMP=", 5) == 0) {
            env += L"TEMP=" + dir;
            temp = true;
        } else if (_wcsnicmp(p, L"TMP=", 4) == 0) {
            env += L"TMP=" + dir;
            tmp = true;
        } else {
            env += p;
        }
        env += L'\0';
    }
    if (block) FreeEnvironmentStringsW(block);
    if (!temp) env += L"TEMP=" + dir + L'\0';
    if (!tmp) env += L"TMP=" + dir + L'\0';
    return env + L'\0';
}

bool RunYtDlpIn(const std::wstring& tempDir, const std::wstring& args, HANDLE stopEvent, std::string& output,
                std::wstring& error);

// Execute yt-dlp et recupere sa sortie (stdout et stderr). Faux si stopEvent ou delai depasse.
// Rien n'est laisse dans le systeme : dossier temporaire a cote de l'exe, supprime a la fin,
// et yt-dlp tue avec ses processus enfants s'il faut l'interrompre.
bool RunYtDlp(const std::wstring& args, HANDLE stopEvent, std::string& output, std::wstring& error)
{
    static std::atomic<unsigned> runs{0};
    std::wstring tempDir = YtDlpTempRoot() + L"\\" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                           std::to_wstring(++runs);
    CreateDirectoryW(YtDlpTempRoot().c_str(), nullptr);
    if (!CreateDirectoryW(tempDir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        error = L"dossier temporaire impossible à créer à côté de MicroRadio.exe";
        return false;
    }
    bool ok = RunYtDlpIn(tempDir, args, stopEvent, output, error);
    // Les fichiers peuvent rester verrouilles un instant apres la fin du processus.
    for (int i = 0; i < 20 && GetFileAttributesW(tempDir.c_str()) != INVALID_FILE_ATTRIBUTES; ++i) {
        DeleteTree(tempDir);
        if (GetFileAttributesW(tempDir.c_str()) != INVALID_FILE_ATTRIBUTES) Sleep(100);
    }
    RemoveDirectoryW(YtDlpTempRoot().c_str());  // seulement s'il est vide (autre yt-dlp en cours)
    return ok;
}

bool RunYtDlpIn(const std::wstring& tempDir, const std::wstring& args, HANDLE stopEvent, std::string& output,
                std::wstring& error)
{
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    HANDLE readPipe = nullptr, writePipe = nullptr;
    if (!CreatePipe(&readPipe, &writePipe, &sa, 1 << 16)) {
        error = L"yt-dlp n'a pas pu être lancé";
        return false;
    }
    SetHandleInformation(readPipe, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOEXW si = {};
    si.StartupInfo.cb = sizeof si.StartupInfo;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = writePipe;

    // yt-dlp n'herite que de son tube : sans cette liste, il recevrait toutes les poignees
    // heritables du moment (dont le tube d'un autre yt-dlp lance en meme temps).
    SIZE_T attrSize = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
    std::vector<char> attrBuf(attrSize);
    LPPROC_THREAD_ATTRIBUTE_LIST attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuf.data());
    bool listed = attrSize && InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize);
    if (listed && UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, &writePipe,
                                            sizeof writePipe, nullptr, nullptr)) {
        si.StartupInfo.cb = sizeof si;
        si.lpAttributeList = attrs;
    }

    // Job : fermer sa poignee tue yt-dlp et le processus Python qu'il lance, meme si
    // MicroRadio est arrete brutalement.
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (job && !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) {
        CloseHandle(job);
        job = nullptr;
    }

    PROCESS_INFORMATION pi = {};
    std::wstring cmd = L"\"" + YtDlpPath() + L"\" " + args;
    std::wstring env = EnvironmentWithTemp(tempDir);
    DWORD flags = CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT |
                  (si.lpAttributeList ? EXTENDED_STARTUPINFO_PRESENT : 0);
    BOOL started = CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, TRUE, flags, &env[0], ExeDir().c_str(),
                                  &si.StartupInfo, &pi);
    if (listed) DeleteProcThreadAttributeList(attrs);
    CloseHandle(writePipe);
    if (!started) {
        CloseHandle(readPipe);
        if (job) CloseHandle(job);
        error = L"yt-dlp n'a pas pu être lancé";
        return false;
    }
    if (job && !AssignProcessToJobObject(job, pi.hProcess)) {
        CloseHandle(job);
        job = nullptr;
    }
    ResumeThread(pi.hThread);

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
    if (!ok) {
        if (job) TerminateJobObject(job, 1);  // yt-dlp et ses enfants
        else TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 2000);
    }
    if (job) CloseHandle(job);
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

// Empreinte SHA-256 d'un fichier en hexadecimal minuscule, vide en cas d'erreur.
std::string Sha256File(const std::wstring& path)
{
    std::string hex;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f != INVALID_HANDLE_VALUE && BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0)) &&
        BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0))) {
        std::vector<UCHAR> buf(1 << 16);
        DWORD got = 0;
        bool ok;
        while ((ok = ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) != FALSE) && got)
            if (!BCRYPT_SUCCESS(BCryptHashData(hash, buf.data(), got, 0))) {
                ok = false;
                break;
            }
        UCHAR digest[32];
        if (ok && BCRYPT_SUCCESS(BCryptFinishHash(hash, digest, sizeof digest, 0))) {
            for (UCHAR d : digest) {
                hex += "0123456789abcdef"[d >> 4];
                hex += "0123456789abcdef"[d & 15];
            }
        }
    }
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    return hex;
}

// L'exe telecharge n'est garde que si son empreinte est celle publiee avec la version.
DWORD WINAPI DownloadThread(void* p)
{
    DownloadJob* job = static_cast<DownloadJob*>(p);
    avformat_network_init();
    std::wstring part = YtDlpPath() + L".part";
    DeleteFileW(part.c_str());
    std::string sums, expected;
    // Telechargement par FFmpeg, comme le reste : pas de cache Internet de Windows (WinINet).
    bool ok = DownloadFile(kYtDlpDownloadUrl, part, kYtDlpMaxSize, NoInterrupt, nullptr) && LooksLikeExe(part) &&
              ReadUrlText(kYtDlpSumsUrl, NoInterrupt, nullptr, sums) &&
              !(expected = YtDlpChecksum(sums)).empty() && Sha256File(part) == expected &&
              MoveFileExW(part.c_str(), YtDlpPath().c_str(), MOVEFILE_REPLACE_EXISTING);
    if (!ok) DeleteFileW(part.c_str());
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

std::string YtDlpChecksum(const std::string& sums)
{
    size_t pos = 0;
    while (pos < sums.size()) {
        size_t end = sums.find('\n', pos);
        if (end == std::string::npos) end = sums.size();
        std::string line = sums.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        size_t name = line.find_first_not_of(" *", 64);  // "*" : marque de fichier binaire
        if (line.size() < 66 || line[64] != ' ' || name == std::string::npos || line.compare(name, std::string::npos, "yt-dlp.exe") != 0)
            continue;
        std::string hex = line.substr(0, 64);
        for (char& c : hex) {
            if (c >= 'A' && c <= 'F') c = (char)(c - 'A' + 'a');
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return {};
        }
        return hex;
    }
    return {};
}

std::wstring YtDlpPath() { return ExeDir() + L"yt-dlp.exe"; }

void CleanYtDlpTemp() { DeleteTree(YtDlpTempRoot()); }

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
    // Entre guillemets, des \ juste avant le guillemet fermant doivent etre doubles,
    // sinon le dernier echapperait le guillemet.
    std::wstring quoted = Utf8ToWide(url);
    for (size_t i = quoted.size(); i > 0 && quoted[i - 1] == L'\\'; --i) quoted += L'\\';
    // Meilleur flux audio seul ; pour un direct sans flux audio seul, le 93 (360p, son 128k),
    // sinon n'importe lequel. fulltitle : titre sans la date ajoutee aux directs.
    // --no-cache-dir : pas de cache dans le profil (~/.cache/yt-dlp) ; --ignore-config : aucun
    // fichier de configuration de l'utilisateur n'est lu.
    std::wstring args = L"--no-cache-dir --ignore-config --no-playlist --no-warnings --encoding utf-8 -f \"ba/93/b\" "
                        L"--print fulltitle --print urls -- \"" + quoted + L"\"";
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
