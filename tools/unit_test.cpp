// Tests unitaires des fonctions sans reseau : JsonGet, liens YouTube, sommes de yt-dlp,
// listes .pls / .m3u, INI (un fichier temporaire pour l'encodage).
// Compilation et lancement :  ./build/build_tests.sh
#include <windows.h>
#include <stdio.h>
#include "../src/config.h"
#include "../src/json_path.h"
#include "../src/playlist.h"
#include "../src/util.h"
#include "../src/youtube.h"

static int g_failures = 0;
static int g_checks = 0;

static void Check(bool ok, const char* what, int line)
{
    ++g_checks;
    if (!ok) {
        ++g_failures;
        printf("ECHEC ligne %d : %s\n", line, what);
    }
}
#define CHECK(x) Check((x), #x, __LINE__)

static std::string Json(const char* json, const char* path)
{
    std::string out;
    return JsonGet(json, path, out) ? out : "<absent>";
}

static void TestJson()
{
    CHECK(Json("{\"now\":{\"secondLine\":\"FIP\"}}", "now.secondLine") == "FIP");
    CHECK(Json("[{\"a\":1},{\"a\":2}]", "1.a") == "2");
    CHECK(Json("{\"a\":[\"x\",\"y\"]}", "a.x") == "<absent>");  // index non numerique
    CHECK(Json("{\"a\":[\"x\"]}", "a.5") == "<absent>");
    CHECK(Json("{\"a\":null}", "a") == "<absent>");
    CHECK(Json("{\"a\":{\"b\":1}}", "a") == "<absent>");         // objet : pas une valeur
    CHECK(Json("{\"a\":true,\"b\":12.5}", "b") == "12.5");
    CHECK(Json("{\"skip\":{\"x\":[1,{\"y\":\"}\"}]},\"t\":\"ok\"}", "t") == "ok");
    CHECK(Json("{\"t\":\"a\\\"b\\\\c\\n\"}", "t") == "a\"b\\c\n");
    CHECK(Json("{\"t\":\"\\u00e9\"}", "t") == "\xC3\xA9");                 // é
    CHECK(Json("{\"t\":\"\\ud83c\\udfb5\"}", "t") == "\xF0\x9F\x8E\xB5");  // note de musique
    // Moitie de paire seule : caractere de remplacement U+FFFD, la suite est gardee.
    CHECK(Json("{\"t\":\"a\\ud83cb\"}", "t") == "a\xEF\xBF\xBD" "b");
    CHECK(Json("{\"t\":\"\\udfb5\"}", "t") == "\xEF\xBF\xBD");
    CHECK(Json("{\"t\":\"\\ud83c\\u00e9\"}", "t") == "\xEF\xBF\xBD\xC3\xA9");
    CHECK(Json("{\"t\":\"tronque", "t") == "<absent>");
    CHECK(Json("", "t") == "<absent>");
}

static void TestYouTube()
{
    const std::wstring w = L"https://www.youtube.com/watch?v=dQw4w9WgXcQ";
    CHECK(IsYouTubeUrl(L"https://youtu.be/dQw4w9WgXcQ"));
    CHECK(IsYouTubeUrl(L"https://music.youtube.com/watch?v=dQw4w9WgXcQ"));
    CHECK(!IsYouTubeUrl(L"https://youtube.com.example.org/watch?v=dQw4w9WgXcQ"));
    CHECK(!IsYouTubeUrl(L"youtube.com et autre chose"));
    CHECK(CanonicalYouTubeUrl(L"https://youtu.be/dQw4w9WgXcQ?t=42") == w);
    CHECK(CanonicalYouTubeUrl(L"https://m.youtube.com/watch?feature=x&v=dQw4w9WgXcQ") == w);
    CHECK(CanonicalYouTubeUrl(L"https://www.youtube.com/shorts/dQw4w9WgXcQ") == w);
    CHECK(CanonicalYouTubeUrl(L"https://www.youtube.com/live/dQw4w9WgXcQ") == w);
    // Sans identifiant : garde tel quel (et surtout sans planter).
    CHECK(CanonicalYouTubeUrl(L"https://youtu.be") == L"https://youtu.be");
    CHECK(CanonicalYouTubeUrl(L"youtu.be") == L"youtu.be");
    CHECK(CanonicalYouTubeUrl(L"https://youtu.be/") == L"https://youtu.be/");
    CHECK(CanonicalYouTubeUrl(L"https://www.youtube.com/@LofiGirl/live") == L"https://www.youtube.com/@LofiGirl/live");
    CHECK(CanonicalYouTubeUrl(L"https://www.youtube.com/watch?v=court") == L"https://www.youtube.com/watch?v=court");
}

static void TestYtDlpChecksum()
{
    const std::string h = "f5389d3698ecde4ef06f4e6b1ce0294fe9ac1396228c8990b8d3416d6d177a7d";
    const std::string other = "0066dbac3c124028e2dcae2a197fccee33cd91f456313d24f7af89fd54590e98";
    CHECK(YtDlpChecksum(other + "  yt-dlp_arm64.exe\n" + h + "  yt-dlp.exe\r\n" + other + "  yt-dlp.exe.zip\n") == h);
    CHECK(YtDlpChecksum("F5389D3698ECDE4EF06F4E6B1CE0294FE9AC1396228C8990B8D3416D6D177A7D *yt-dlp.exe") == h);
    CHECK(YtDlpChecksum(other + "  yt-dlp_x86.exe\n").empty());
    CHECK(YtDlpChecksum("zz" + h.substr(2) + "  yt-dlp.exe").empty());
    CHECK(YtDlpChecksum("abc  yt-dlp.exe").empty());
    CHECK(YtDlpChecksum("").empty());
}

static void TestPlaylist()
{
    CHECK(PlaylistFirstUrl("[playlist]\r\nNumberOfEntries=2\r\nFile1=https://a/flux\r\nTitle1=x\r\nFile2=http://b\r\n") ==
          "https://a/flux");
    CHECK(PlaylistFirstUrl("#EXTM3U\n#EXTINF:-1,Radio\n  http://c/flux.mp3  \n") == "http://c/flux.mp3");
    CHECK(PlaylistFirstUrl("#EXTM3U\n#EXT-X-VERSION:3\nseg1.ts\n").empty());  // HLS
    CHECK(PlaylistFirstUrl("relatif.mp3\n").empty());
}

// SaveConfig garde l'encodage du fichier (UTF-16 ou UTF-8 avec BOM).
static void TestSaveEncoding()
{
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    std::wstring path = std::wstring(dir) + L"microradio_test.ini";
    Config cfg;
    cfg.stations.resize(1);
    cfg.videos.resize(1);
    cfg.videos[0].name = L"Clip \xD83C\xDFB5";
    cfg.videos[0].url = L"https://youtu.be/dQw4w9WgXcQ";

    const std::string boms[] = {std::string("\xFF\xFE", 2), "\xEF\xBB\xBF", ""};
    for (const std::string& bom : boms) {
        std::wstring ini = L"[R]\r\nName=Été\r\nUrl=https://a\r\n";
        std::string bytes = bom;
        if (bom.size() == 2) bytes.append((const char*)ini.data(), ini.size() * sizeof(wchar_t));
        else bytes += WideToUtf8(ini);
        HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        DWORD done = 0;
        WriteFile(f, bytes.data(), (DWORD)bytes.size(), &done, nullptr);
        CloseHandle(f);

        CHECK(SaveConfig(path, cfg));
        char head[3] = {};
        f = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        ReadFile(f, head, 3, &done, nullptr);
        CloseHandle(f);
        CHECK(std::string(head, bom.size()) == bom);
        CHECK(bom.size() || head[0] == '[');
    }
    DeleteFileW(path.c_str());
}

// Etat garde dans la section [MicroRadio] de l'INI (plus rien dans le registre).
static void TestState()
{
    Config cfg;
    cfg.stations.resize(1);
    cfg.stations[0].url = L"https://a";
    cfg.state.lastStation = L"https://icecast.radiofrance.fr/fip-hifi.aac";
    cfg.state.showVideos = false;
    cfg.state.history.push_back(HistoryEntry{L"2026-11-01 12:00:05", L"Artiste - Titre | remix"});
    cfg.state.history.push_back(HistoryEntry{L"2026-10-31 21:45", L"Titre\r\nsur deux lignes"});
    std::wstring ini = ReplaceManaged(L"[Radio1]\r\nUrl=https://a\r\n", cfg);
    CHECK(ini.find(L"[MicroRadio]\r\nLastStation=https://icecast.radiofrance.fr/fip-hifi.aac\r\n") != std::wstring::npos);
    CHECK(ini.find(L"History=2026-11-01 12:00:05 | Artiste - Titre | remix\r\n") != std::wstring::npos);

    Config back;
    ParseConfig(ini, back);
    CHECK(back.stations.size() == 1);  // [MicroRadio] n'est pas une radio
    CHECK(back.state.lastStation == cfg.state.lastStation);
    CHECK(!back.state.showVideos);
    CHECK(back.state.history.size() == 2);
    CHECK(back.state.history[0].time == L"2026-11-01 12:00:05" &&
          back.state.history[0].title == L"Artiste - Titre | remix");
    CHECK(back.state.history[1].time == L"2026-10-31 21:45" && back.state.history[1].title == L"Titre  sur deux lignes");
    CHECK(ReplaceManaged(ini, back) == ini);  // stable d'un enregistrement a l'autre

    Config bad;
    ParseConfig(L"[MicroRadio]\r\n; rien\r\nHistory=sans barre\r\nHistory= | sans heure\r\nUrl=https://x\r\n", bad);
    CHECK(bad.state.showVideos && bad.state.lastStation.empty() && bad.state.history.empty());
    CHECK(bad.stations.empty());
}

static void TestConfig()
{
    Config cfg;
    ParseConfig(L"; commentaire\r\n"
                L"[Radio1]\r\nName = FIP \r\nUrl=https://a\r\nMetadataField=now.secondLine\r\n"
                L"[Sans url]\r\nName=x\r\n"
                L"[VideoGames]\r\nUrl=https://b\r\n"
                L"[Video1]\r\nName=Clip\r\nUrl=https://youtu.be/dQw4w9WgXcQ\r\n"
                L"[video12]\nUrl=https://c",
                cfg);
    CHECK(cfg.stations.size() == 2);
    CHECK(cfg.stations[0].name == L"FIP" && cfg.stations[0].url == L"https://a");
    CHECK(cfg.stations[0].metadataField == L"now.secondLine");
    CHECK(cfg.stations[1].url == L"https://b");  // [VideoGames] reste une radio
    CHECK(cfg.videos.size() == 2);
    CHECK(cfg.videos[0].name == L"Clip" && cfg.videos[1].url == L"https://c");

    Config many;
    std::wstring ini;
    for (int i = 0; i < 12; ++i) ini += L"[R" + std::to_wstring(i) + L"]\nUrl=u" + std::to_wstring(i) + L"\n";
    ParseConfig(ini, many);
    CHECK(many.stations.size() == kMaxStations);
}

static void TestReplaceManaged()
{
    const std::wstring before =
        L"[Radio1]\r\nUrl=https://a\r\n\r\n"
        L"; Vidéos YouTube ajoutées depuis le menu (5 au maximum, la plus récente en tête)\r\n"
        L"[Video1]\r\nName=Ancienne\r\nUrl=https://old\r\n\r\n"
        L"; ma radio jazz\r\n"
        L"[VideoGames]\r\nUrl=https://b\r\n";
    Config mine;
    mine.videos.resize(1);
    mine.videos[0].name = L"Titre\nsur deux lignes\t!";
    mine.videos[0].url = L"https://youtu.be/dQw4w9WgXcQ";
    const Station video = mine.videos[0];
    std::wstring after = ReplaceManaged(before, mine);

    CHECK(after.find(L"https://old") == std::wstring::npos);
    CHECK(after.find(L"[VideoGames]\r\nUrl=https://b") != std::wstring::npos);  // radio gardee
    CHECK(after.find(L"; ma radio jazz") != std::wstring::npos);               // commentaire garde
    CHECK(after.find(L"Name=Titre sur deux lignes !\r\n") != std::wstring::npos);
    size_t comment = after.find(L"; Vidéos YouTube");
    CHECK(comment != std::wstring::npos && after.find(L"; Vidéos YouTube", comment + 1) == std::wstring::npos);

    // Relu, le fichier donne bien les memes radios et la nouvelle video.
    Config cfg;
    ParseConfig(after, cfg);
    CHECK(cfg.stations.size() == 2 && cfg.videos.size() == 1);
    CHECK(cfg.videos[0].url == video.url);

    // Un second enregistrement ne change plus rien (pas de lignes vides qui s'accumulent).
    CHECK(ReplaceManaged(after, mine) == after);
    // Sans video : plus de section ni de commentaire.
    mine.videos.clear();
    std::wstring none = ReplaceManaged(after, mine);
    CHECK(none.find(L"[Video1]") == std::wstring::npos && none.find(L"; Vidéos YouTube") == std::wstring::npos);
}

int wmain()
{
    TestJson();
    TestYouTube();
    TestYtDlpChecksum();
    TestPlaylist();
    TestConfig();
    TestState();
    TestReplaceManaged();
    TestSaveEncoding();
    printf("%d verifications, %d echec(s)\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
