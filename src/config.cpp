#include "config.h"
#include "util.h"
#include <stdlib.h>
#include <string.h>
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

// Encodage lu, pour reecrire le fichier dans le meme. Un fichier Windows-1252 est reecrit
// en UTF-8 : les titres de videos (emoji...) n'y tiendraient pas, et il est relu sans souci.
enum class Encoding { Utf8, Utf8Bom, Utf16 };

// Ecriture dans un fichier temporaire (a cote) puis remplacement : jamais de fichier tronque.
static bool ReplaceFile(const std::wstring& path, const std::string& data)
{
    std::wstring tmp = path + L".tmp";
    DeleteFileW(tmp.c_str());
    if (!WriteAll(tmp, data.data(), (DWORD)data.size())) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}

// Accepte UTF-16 LE (BOM), UTF-8 avec ou sans BOM, sinon Windows-1252.
static std::wstring Decode(const std::string& b, Encoding* enc = nullptr)
{
    Encoding e = Encoding::Utf8;
    std::wstring text;
    if (b.size() >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) {
        e = Encoding::Utf16;
        text.resize((b.size() - 2) / 2);
        if (!text.empty()) memcpy(&text[0], b.data() + 2, text.size() * sizeof(wchar_t));
    } else if (b.size() >= 3 && b.compare(0, 3, "\xEF\xBB\xBF") == 0) {
        e = Encoding::Utf8Bom;
        text = Utf8ToWide(b.substr(3));
    } else {
        text = Utf8ToWide(b);
    }
    if (enc) *enc = e;
    return text;
}

static std::string Encode(const std::wstring& text, Encoding enc)
{
    if (enc == Encoding::Utf16) {
        std::string b = "\xFF\xFE";
        b.append((const char*)text.data(), text.size() * sizeof(wchar_t));
        return b;
    }
    return (enc == Encoding::Utf8Bom ? "\xEF\xBB\xBF" : "") + WideToUtf8(text);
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

// Section [MicroRadio] : l'etat garde entre deux lancements (pas une radio).
static bool IsStateSection(const std::wstring& line) { return _wcsicmp(line.c_str(), L"[MicroRadio]") == 0; }

static const wchar_t kVideosComment[] =
    L"; Vidéos YouTube ajoutées depuis le menu (5 au maximum, la plus récente en tête)";
static const wchar_t kStateComment[] =
    L"; État de MicroRadio, écrit automatiquement : dernière radio, sous-menu des vidéos, derniers titres";

// Ligne d'historique : "AAAA-MM-JJ HH:MM:SS | Titre".
static bool ParseHistory(const std::wstring& value, HistoryEntry& e)
{
    size_t bar = value.find(L'|');
    if (bar == std::wstring::npos) return false;
    e.time = Trim(value.substr(0, bar));
    e.title = Trim(value.substr(bar + 1));
    return !e.time.empty() && !e.title.empty();
}

void ParseConfig(const std::wstring& text, Config& cfg)
{
    // Chaque section [..] commence une nouvelle radio (son nom de section est libre),
    // sauf [VideoN] qui est une video et [MicroRadio] qui est l'etat.
    enum class Section { Station, Video, State } section = Section::Station;
    Station cur;
    auto flush = [&]() {
        if (section != Section::State) {
            std::vector<Station>& list = section == Section::Video ? cfg.videos : cfg.stations;
            if (!cur.url.empty() && list.size() < (section == Section::Video ? kMaxVideos : kMaxStations))
                list.push_back(cur);
        }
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
            section = IsStateSection(line) ? Section::State : IsVideoSection(line) ? Section::Video : Section::Station;
            continue;
        }
        size_t eq = line.find(L'=');
        if (eq == std::wstring::npos) continue;
        std::wstring key = Trim(line.substr(0, eq));
        std::wstring value = Trim(line.substr(eq + 1));
        if (section == Section::State) {
            HistoryEntry e;
            if (_wcsicmp(key.c_str(), L"LastStation") == 0) cfg.state.lastStation = value;
            else if (_wcsicmp(key.c_str(), L"ShowVideos") == 0) cfg.state.showVideos = value != L"0";
            else if (_wcsicmp(key.c_str(), L"History") == 0 && ParseHistory(value, e)) cfg.state.history.push_back(e);
        } else if (_wcsicmp(key.c_str(), L"Name") == 0) {
            cur.name = value;
        } else if (_wcsicmp(key.c_str(), L"Url") == 0) {
            cur.url = value;
        } else if (_wcsicmp(key.c_str(), L"MetadataUrl") == 0) {
            cur.metadataUrl = value;
        } else if (_wcsicmp(key.c_str(), L"MetadataField") == 0) {
            cur.metadataField = value;
        }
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

std::wstring ReplaceManaged(const std::wstring& text, const Config& cfg)
{
    // On retire les sections [VideoN] et [MicroRadio] (sauf les commentaires de l'utilisateur
    // qui s'y trouvent) et nos commentaires, puis on les remet a la fin.
    std::wstring kept;
    bool managed = false;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find(L'\n', pos);
        if (end == std::wstring::npos) end = text.size();
        std::wstring raw = text.substr(pos, end - pos);
        pos = end + 1;
        if (!raw.empty() && raw.back() == L'\r') raw.pop_back();
        std::wstring line = Trim(raw);
        if (!line.empty() && line[0] == L'[') managed = IsVideoSection(line) || IsStateSection(line);
        if (line == kVideosComment || line == kStateComment) continue;
        if (managed && (line.empty() || (line[0] != L';' && line[0] != L'#'))) continue;
        kept += raw + L"\r\n";
    }
    while (!kept.empty() && iswspace(kept.back())) kept.pop_back();
    kept += L"\r\n";

    const std::vector<Station>& videos = cfg.videos;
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

    const AppState& st = cfg.state;
    kept += L"\r\n";
    kept += kStateComment;
    kept += L"\r\n[MicroRadio]\r\n";
    kept += L"LastStation=" + OneLine(st.lastStation) + L"\r\n";
    kept += st.showVideos ? L"ShowVideos=1\r\n" : L"ShowVideos=0\r\n";
    for (const HistoryEntry& e : st.history)
        kept += L"History=" + OneLine(e.time) + L" | " + OneLine(e.title) + L"\r\n";
    return kept;
}

bool SaveConfig(const std::wstring& path, const Config& cfg)
{
    std::string bytes;
    if (!ReadAll(path, bytes)) return false;
    Encoding enc;
    std::wstring text = Decode(bytes, &enc);
    return ReplaceFile(path, Encode(ReplaceManaged(text, cfg), enc));
}
