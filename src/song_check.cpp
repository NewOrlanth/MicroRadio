#include "song_check.h"
#include "json_path.h"
#include "playlist.h"
#include "util.h"

namespace {

const int kMaxResults = 10;

// Separe "Artiste - Titre" (ou avec un point median, comme FIP, ou un tiret long).
bool SplitArtist(const std::wstring& s, std::wstring& artist, std::wstring& title)
{
    static const wchar_t* const kSeparators[] = {L" - ", L" \x2022 ", L" \x2013 ", L" \x2014 "};
    for (const wchar_t* sep : kSeparators) {
        size_t i = s.find(sep);
        if (i == std::wstring::npos) continue;
        artist = s.substr(0, i);
        title = s.substr(i + wcslen(sep));
        return !artist.empty() && !title.empty();
    }
    return false;
}

// Forme de comparaison : minuscules, sans accents, lettres et chiffres seulement
// ("E.R Thorpe" et "E.R. Thorpe" donnent tous deux "erthorpe").
std::wstring Simplify(const std::wstring& s)
{
    int n = FoldStringW(MAP_COMPOSITE, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring decomposed(n > 0 ? n : 0, L'\0');
    if (n > 0) FoldStringW(MAP_COMPOSITE, s.c_str(), (int)s.size(), &decomposed[0], n);
    std::wstring out;
    for (wchar_t c : decomposed) {
        if (c >= 0x300 && c <= 0x36F) continue;  // accents separes par la decomposition
        if (IsCharAlphaNumericW(c)) out += (wchar_t)(UINT_PTR)CharLowerW((LPWSTR)(UINT_PTR)c);
    }
    return out;
}

// L'un contient l'autre ("pnk" et "pnkfeatnateruess", "just give me a reason (feat...)").
// Un nom de moins de 3 caracteres ("m", "u2") doit etre identique : sinon il serait
// contenu dans presque n'importe quel autre.
bool Matches(const std::wstring& a, const std::wstring& b)
{
    if (a.empty() || b.empty()) return false;
    if (a.size() < 3 || b.size() < 3) return a == b;
    return a.find(b) != std::wstring::npos || b.find(a) != std::wstring::npos;
}

int NoInterrupt(void*) { return 0; }

struct Job {
    HWND notify;
    UINT msg;
    SongCheck* result;
};

// Vrai si iTunes connait la chanson, faux sinon ; reachable est faux si iTunes n'a pas repondu.
bool KnownByItunes(const std::wstring& artist, const std::wstring& title, bool& reachable)
{
    std::string url = WideToUtf8(L"https://itunes.apple.com/search?entity=song&limit=" +
                                 std::to_wstring(kMaxResults) + L"&term=" + UrlEncode(artist + L" " + title));
    std::string body, count;
    reachable = ReadUrlText(url, NoInterrupt, nullptr, body) && JsonGet(body, "resultCount", count);
    if (!reachable) return false;
    std::wstring a = Simplify(artist), t = Simplify(title);
    for (int i = 0; i < kMaxResults; ++i) {
        std::string index = std::to_string(i), ra, rt;
        if (!JsonGet(body, "results." + index + ".artistName", ra)) break;
        JsonGet(body, "results." + index + ".trackName", rt);
        if (Matches(a, Simplify(Utf8ToWide(ra))) && Matches(t, Simplify(Utf8ToWide(rt)))) return true;
    }
    return false;
}

DWORD WINAPI CheckThread(void* p)
{
    Job* job = static_cast<Job*>(p);
    std::wstring artist, title;
    if (SplitArtist(job->result->title, artist, title)) {
        bool reachable = false;
        job->result->song = KnownByItunes(artist, title, reachable) || !reachable;
    }
    if (!PostMessageW(job->notify, job->msg, 0, (LPARAM)job->result)) delete job->result;
    delete job;
    return 0;
}

}  // namespace

void CheckSong(HWND notify, UINT msg, const std::wstring& title, const std::wstring& time)
{
    Job* job = new Job{notify, msg, new SongCheck{title, time, false}};
    HANDLE h = CreateThread(nullptr, 0, CheckThread, job, 0, nullptr);
    if (h) {
        CloseHandle(h);
    } else {
        delete job->result;
        delete job;
    }
}
