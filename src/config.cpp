#include "config.h"
#include "util.h"
#include <stdlib.h>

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
    ";   MetadataField Chemin du titre dans la réponse JSON (champs séparés par des points)\r\n"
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

static std::wstring IniPath()
{
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, ARRAYSIZE(buf));
    std::wstring p(buf, n);
    return p.substr(0, p.find_last_of(L"\\/") + 1) + L"MicroRadio.ini";
}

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

static void Parse(const std::wstring& text, Config& cfg)
{
    // Chaque section [..] commence une nouvelle radio (son nom de section est libre).
    Station cur;
    auto flush = [&]() {
        if (!cur.url.empty() && cfg.stations.size() < kMaxStations) cfg.stations.push_back(cur);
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
    path = IniPath();
    std::string bytes;
    if (ReadAll(path, bytes)) {
        Parse(Decode(bytes), cfg);
        return ConfigResult::Loaded;
    }
    Parse(Decode(kDefaultIni), cfg);
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES &&
        WriteAll(path, kDefaultIni, sizeof kDefaultIni - 1))
        return ConfigResult::Created;
    return ConfigResult::Error;
}
