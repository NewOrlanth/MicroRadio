#include "config.h"
#include "util.h"
#include <stdlib.h>
#include <wctype.h>

static const char kDefaultIni[] =
    "; Configuration de MicroRadio\r\n"
    ";\r\n"
    "; Une section par radio, 10 au maximum. La dernière écoutée reprend au lancement.\r\n"
    "; S'il y a plusieurs radios, le clic droit permet de choisir.\r\n"
    ";\r\n"
    ";   Name          Nom affiché (vide = nom envoyé par la radio)\r\n"
    ";   Url           Adresse du flux : MP3, AAC, Ogg (Vorbis, Opus, FLAC), HLS (.m3u8)\r\n"
    ";                 ou liste .pls / .m3u\r\n"
    ";   MetadataUrl   Optionnel : API JSON donnant le titre en cours, pour les radios\r\n"
    ";                 qui ne l'envoient pas dans le flux (comme FIP)\r\n"
    ";   MetadataField Chemin du titre dans la réponse JSON (champs séparés par des points).\r\n"
    ";                 Plusieurs chemins séparés par | sont joints par \" - \" (artiste|titre)\r\n"
    ";\r\n"
    "; L'historique ne garde que les chansons : un titre \"Artiste - Titre\" que la\r\n"
    "; recherche iTunes connaît (sans réponse d'iTunes, tout titre avec un artiste).\r\n"
    ";\r\n"
    "; Autres stations FIP (flux https://icecast.radiofrance.fr/<flux>-hifi.aac, API n°) :\r\n"
    ";   fipgroove 66, fipworld 69, fipnouveautes 70, fipreggae 71, fipelectro 74,\r\n"
    ";   fipmetal 77, fippop 78, fiphiphop 95\r\n"
    "\r\n"
    "[Radio1]\r\n"
    "Name=FIP\r\n"
    "Url=https://icecast.radiofrance.fr/fip-hifi.aac\r\n"
    "MetadataUrl=https://api.radiofrance.fr/livemeta/live/7/transistor_musical_player\r\n"
    "MetadataField=now.secondLine\r\n"
    "\r\n"
    "[Radio2]\r\n"
    "Name=FIP Jazz\r\n"
    "Url=https://icecast.radiofrance.fr/fipjazz-hifi.aac\r\n"
    "MetadataUrl=https://api.radiofrance.fr/livemeta/live/65/transistor_musical_player\r\n"
    "MetadataField=now.secondLine\r\n"
    "\r\n"
    "[Radio3]\r\n"
    "Name=FIP Rock\r\n"
    "Url=https://icecast.radiofrance.fr/fiprock-hifi.aac\r\n"
    "MetadataUrl=https://api.radiofrance.fr/livemeta/live/64/transistor_musical_player\r\n"
    "MetadataField=now.secondLine\r\n";

static bool ReadAll(const std::wstring& path, std::string& out)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD size = GetFileSize(f, nullptr), got = 0;
    bool ok = size != INVALID_FILE_SIZE && size < (1u << 20);
    if (ok) {
        out.resize(size);
        ok = ReadFile(f, &out[0], size, &got, nullptr) && got == size;
    }
    CloseHandle(f);
    return ok;
}

static bool WriteAll(const std::wstring& path, const char* data, DWORD size)
{
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD done = 0;
    bool ok = WriteFile(f, data, size, &done, nullptr) && done == size;
    CloseHandle(f);
    return ok;
}

// Accepte UTF-16 LE (BOM), UTF-8 avec ou sans BOM, sinon Windows-1252.
static std::wstring Decode(const std::string& b)
{
    if (b.size() >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE)
        return std::wstring((const wchar_t*)(b.data() + 2), (b.size() - 2) / 2);
    if (b.size() >= 3 && b.compare(0, 3, "\xEF\xBB\xBF") == 0)
        return Utf8ToWide(b.substr(3));
    return Utf8ToWide(b);
}

static std::wstring Trim(const std::wstring& s)
{
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return {};
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}

// Section [VideoN] (N : chiffres) : une video YouTube ajoutee depuis le menu. Une radio
// peut donc s'appeler [VideoGames] ou [Videos musicales] sans etre prise pour une video.
static bool IsVideoSection(const std::wstring& line)
{
    if (line.size() < 8 || line[0] != L'[' || line.back() != L']' || _wcsnicmp(line.c_str() + 1, L"Video", 5) != 0)
        return false;
    for (size_t i = 6; i + 1 < line.size(); ++i)
        if (line[i] < L'0' || line[i] > L'9') return false;
    return true;
}

// Une valeur tient sur une ligne : les sauts de ligne et tabulations deviennent des espaces.
static std::wstring OneLine(const std::wstring& s)
{
    std::wstring out = s;
    for (wchar_t& c : out)
        if (c < L' ') c = L' ';
    return Trim(out);
}

static const wchar_t kVideosComment[] =
    L"; Vidéos YouTube ajoutées depuis le menu (5 au maximum, la plus récente en tête)";

void ParseConfig(const std::wstring& text, Config& cfg)
{
    // Chaque section [..] commence une nouvelle radio (son nom de section est libre),
    // sauf [VideoN] qui est une video.
    Station cur;
    bool video = false;
    auto flush = [&]() {
        std::vector<Station>& list = video ? cfg.videos : cfg.stations;
        if (!cur.url.empty() && list.size() < (video ? kMaxVideos : kMaxStations)) list.push_back(cur);
        cur = Station();
    };
    size_t pos = 0;
    while (pos <= text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring line = Trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == L';' || line[0] == L'#') continue;
        if (line[0] == L'[') {
            flush();
            video = IsVideoSection(line);
            continue;
        }
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = Trim(line.substr(0, eq));
        std::wstring value = Trim(line.substr(eq + 1));
        if (_wcsicmp(key.c_str(), L"Name") == 0) cur.name = value;
        else if (_wcsicmp(key.c_str(), L"Url") == 0) cur.url = value;
        else if (_wcsicmp(key.c_str(), L"MetadataUrl") == 0) cur.metadataUrl = value;
        else if (_wcsicmp(key.c_str(), L"MetadataField") == 0) cur.metadataField = value;
    }
    flush();
}

ConfigResult LoadConfig(Config& cfg, std::wstring& path)
{
    path = ExeDir() + L"MicroRadio.ini";
    std::string bytes;
    if (ReadAll(path, bytes)) {
        ParseConfig(Decode(bytes), cfg);
        return ConfigResult::Loaded;
    }
    ParseConfig(Decode(kDefaultIni), cfg);
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
        WriteAll(path, kDefaultIni, sizeof kDefaultIni - 1))
        return ConfigResult::Created;
    return ConfigResult::Error;
}

std::wstring ReplaceVideos(const std::wstring& text, const std::vector<Station>& videos)
{
    // On retire les sections [VideoN] (sauf les commentaires de l'utilisateur qui s'y trouvent)
    // et notre commentaire, puis on les remet a la fin.
    std::wstring kept;
    bool video = false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring raw = text.substr(pos, end - pos);
        pos = end + 1;
        if (!raw.empty() && raw.back() == L'\r') raw.pop_back();
        std::wstring line = Trim(raw);
        if (!line.empty() && line[0] == L'[') video = IsVideoSection(line);
        if (line == kVideosComment) continue;
        if (video && (line.empty() || (line[0] != L';' && line[0] != L'#'))) continue;
        kept += raw + L"\r\n";
    }
    while (!kept.empty() && iswspace(kept.back())) kept.pop_back();
    kept += L"\r\n";

    if (!videos.empty()) {
        kept += L"\r\n";
        kept += kVideosComment;
        kept += L"\r\n";
        for (size_t i = 0; i < videos.size() && i < kMaxVideos; ++i) {
            kept += L"[Video" + std::to_wstring(i + 1) + L"]\r\n";
            kept += L"Name=" + OneLine(videos[i].name) + L"\r\n";
            kept += L"Url=" + OneLine(videos[i].url) + L"\r\n";
            if (i + 1 < videos.size() && i + 1 < kMaxVideos) kept += L"\r\n";
        }
    }
    return kept;
}

bool SaveVideos(const std::wstring& path, const std::vector<Station>& videos)
{
    std::string bytes;
    if (!ReadAll(path, bytes)) return false;
    std::string out = WideToUtf8(ReplaceVideos(Decode(bytes), videos));

    // Ecriture dans un fichier temporaire puis remplacement, pour ne jamais laisser un INI tronque.
    std::wstring tmp = path + L".tmp";
    DeleteFileW(tmp.c_str());
    if (!WriteAll(tmp, out.data(), (DWORD)out.size())) return false;
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}
