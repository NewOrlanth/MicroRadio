// Tests unitaires des fonctions sans reseau ni fichier : JsonGet, liens YouTube, INI.
// Compilation et lancement :  ./build/build_tests.sh
#include <windows.h>
#include <stdio.h>
#include "../src/config.h"
#include "../src/json_path.h"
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

static void TestReplaceVideos()
{
    const std::wstring before =
        L"[Radio1]\r\nUrl=https://a\r\n\r\n"
        L"; Vidéos YouTube ajoutées depuis le menu (5 au maximum, la plus récente en tête)\r\n"
        L"[Video1]\r\nName=Ancienne\r\nUrl=https://old\r\n\r\n"
        L"; ma radio jazz\r\n"
        L"[VideoGames]\r\nUrl=https://b\r\n";
    std::vector<Station> videos(1);
    videos[0].name = L"Titre\nsur deux lignes\t!";
    videos[0].url = L"https://youtu.be/dQw4w9WgXcQ";
    std::wstring after = ReplaceVideos(before, videos);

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
    CHECK(cfg.videos[0].url == videos[0].url);

    // Un second enregistrement ne change plus rien (pas de lignes vides qui s'accumulent).
    CHECK(ReplaceVideos(after, videos) == after);
    // Sans video : plus de section ni de commentaire.
    std::wstring none = ReplaceVideos(after, {});
    CHECK(none.find(L"[Video1]") == std::wstring::npos && none.find(L"; Vidéos YouTube") == std::wstring::npos);
}

int wmain()
{
    TestJson();
    TestYouTube();
    TestConfig();
    TestReplaceVideos();
    printf("%d verifications, %d echec(s)\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
