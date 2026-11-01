// MicroRadio : lecteur de webradio dans la barre des taches.
#include <windows.h>
#include <shellapi.h>
#include "config.h"
#include "player.h"
#include "resource.h"
#include "song_check.h"
#include "tray.h"
#include "util.h"
#include "youtube.h"

namespace {

const UINT WM_TRAY = WM_APP + 1;
const UINT WM_PLAYER = WM_APP + 2;
const UINT WM_SONG = WM_APP + 3;      // resultat de CheckSong
const UINT WM_YT_TITLE = WM_APP + 4;  // resultat de FetchYouTubeTitle
const UINT WM_YTDLP = WM_APP + 5;     // resultat de DownloadYtDlp
const size_t kMaxTip = 127;       // limite Windows de l'infobulle (128 avec le zero final)
const size_t kMaxMenuTitle = 70;  // longueur max du titre dans le menu
const size_t kMaxHistory = 10;    // derniers titres retenus
const float kVolume = 0.8f;       // volume au lancement, ensuite celui du melangeur de Windows
const wchar_t kRegKey[] = L"Software\\MicroRadio";
const wchar_t kRegLastStation[] = L"LastStation";  // Url de la derniere radio choisie
const wchar_t kRegHistory[] = L"History";          // derniers titres : "AAAA-MM-JJ HH:MM\tTitre"
const wchar_t kRegShowVideos[] = L"ShowVideos";    // 0 : sous-menu des videos YouTube cache

bool LoadShowVideos()
{
    DWORD value = 1, size = sizeof value;
    RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegShowVideos, RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
}

void SaveShowVideos(bool show)
{
    DWORD value = show ? 1 : 0;
    RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, kRegShowVideos, REG_DWORD, &value, sizeof value);
}

// Lien YouTube copie dans le presse-papiers (forme canonique), vide sinon.
std::wstring ClipboardYouTubeUrl(HWND hwnd)
{
    const size_t kMaxText = 2048;  // au-dela, ce n'est pas un lien : on ne copie pas le texte
    std::wstring url;
    if (!OpenClipboard(hwnd)) return url;
    HANDLE data = GetClipboardData(CF_UNICODETEXT);
    const wchar_t* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
    if (text) {
        size_t n = wcsnlen(text, kMaxText);
        if (n < kMaxText) url.assign(text, n);
        GlobalUnlock(data);
    }
    CloseClipboard();
    size_t a = url.find_first_not_of(L" \t\r\n");
    size_t b = url.find_last_not_of(L" \t\r\n");
    url = a == std::wstring::npos ? std::wstring() : url.substr(a, b - a + 1);
    return IsYouTubeUrl(url) ? CanonicalYouTubeUrl(url) : std::wstring();
}

// Derniere radio ecoutee (retrouvee par son Url, pour survivre a un reordonnancement de l'INI).
size_t LoadLastStation(const Config& cfg)
{
    wchar_t url[2048];
    DWORD size = sizeof url;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegLastStation, RRF_RT_REG_SZ, nullptr, url, &size) != ERROR_SUCCESS)
        return 0;
    for (size_t i = 0; i < cfg.stations.size(); ++i)
        if (cfg.stations[i].url == url) return i;
    return 0;
}

void SaveLastStation(const Station& s)
{
    RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, kRegLastStation, REG_SZ, s.url.c_str(),
                    (DWORD)((s.url.size() + 1) * sizeof(wchar_t)));
}

// Date et heure courantes, ex. "2026-10-31 21:45:07". Les secondes servent a trier
// l'historique (les anciennes entrees, sans secondes, restent comparables).
std::wstring Now()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t buf[24];
    wsprintfW(buf, L"%04u-%02u-%02u %02u:%02u:%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    return buf;
}

// Pour le menu : "21:45" si c'est aujourd'hui, sinon "30/10 21:45".
std::wstring ShortTime(const std::wstring& stamp)
{
    if (stamp.size() < 16) return stamp;
    std::wstring hour = stamp.substr(11, 5);
    if (stamp.compare(0, 10, Now(), 0, 10) == 0) return hour;
    return stamp.substr(8, 2) + L"/" + stamp.substr(5, 2) + L" " + hour;
}

struct HistoryEntry {
    std::wstring time;  // "AAAA-MM-JJ HH:MM:SS" (anciennes entrees : sans les secondes)
    std::wstring title;
};

// L'historique est garde dans le registre (REG_MULTI_SZ, le plus recent en tete).
std::vector<HistoryEntry> LoadHistory()
{
    std::vector<HistoryEntry> history;
    DWORD size = 0;
    if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegHistory, RRF_RT_REG_MULTI_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS)
        return history;
    std::wstring buf(size / sizeof(wchar_t) + 1, L'\0');
    if (RegGetValueW(HKEY_CURRENT_USER, kRegKey, kRegHistory, RRF_RT_REG_MULTI_SZ, nullptr, &buf[0], &size) != ERROR_SUCCESS)
        return history;
    for (const wchar_t* p = buf.c_str(); *p && history.size() < kMaxHistory; p += wcslen(p) + 1) {
        std::wstring line = p;
        size_t tab = line.find(L'\t');
        if (tab != std::wstring::npos && tab + 1 < line.size())
            history.push_back(HistoryEntry{line.substr(0, tab), line.substr(tab + 1)});
    }
    return history;
}

void SaveHistory(const std::vector<HistoryEntry>& history)
{
    std::wstring buf;
    for (const HistoryEntry& e : history) {
        buf += e.time + L"\t" + e.title;
        buf += L'\0';
    }
    buf += L'\0';
    RegSetKeyValueW(HKEY_CURRENT_USER, kRegKey, kRegHistory, REG_MULTI_SZ, buf.c_str(),
                    (DWORD)(buf.size() * sizeof(wchar_t)));
}

std::wstring Ellipsize(std::wstring s, size_t max)
{
    if (s.size() > max) {
        // Sans couper en deux un caractere code sur deux wchar_t (emoji...).
        bool pair = s[max - 2] >= 0xD800 && s[max - 2] < 0xDC00;
        s.resize(pair ? max - 2 : max - 1);
        s += L'…';
    }
    return s;
}

// Dans un menu, & sert a souligner une lettre : on le double pour l'afficher.
std::wstring MenuText(const std::wstring& s)
{
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'&') out += L'&';
        out += c;
    }
    return out;
}

// Nom d'une radio pour le menu : Name, sinon le nom du serveur.
std::wstring StationLabel(const Station& s)
{
    if (!s.name.empty()) return s.name;
    size_t a = s.url.find(L"://");
    a = a == std::wstring::npos ? 0 : a + 3;
    return s.url.substr(a, s.url.find(L'/', a) - a);
}

struct App {
    HWND hwnd = nullptr;
    UINT taskbarCreated = 0;
    Config cfg;
    std::wstring iniPath;
    size_t current = 0;      // radio choisie
    bool video = false;      // on joue playingVideo plutot que la radio
    Station playingVideo;
    bool volumeSet = false;  // kVolume deja applique
    TrayIcon tray;
    Player player;
    HICON iconOn = nullptr;
    HICON iconOff = nullptr;

    bool on = false;
    bool finished = false;  // video arrivee a la fin
    PlayerEventType status = PlayerEventType::Connecting;
    bool everPlayed = false;
    bool errorShown = false;
    std::wstring stationName;
    std::wstring title;
    std::wstring menuTitle;  // titre au moment de l'ouverture du menu
    std::wstring error;
    std::vector<HistoryEntry> history;      // derniers titres, le plus recent en tete
    std::vector<HistoryEntry> menuHistory;  // copie au moment de l'ouverture du menu

    // Videos YouTube
    bool showVideos = true;
    bool downloading = false;              // telechargement de yt-dlp en cours
    std::vector<YouTubeTitle> titleCache;  // titres trouves (ou demandes : titre vide)
    std::wstring menuClipUrl;              // lien du presse-papiers a l'ouverture du menu
    std::vector<Station> menuVideos;       // copie au moment de l'ouverture du menu

    std::wstring KnownTitle(const std::wstring& url) const
    {
        for (const Station& v : cfg.videos)
            if (v.url == url && !v.name.empty()) return v.name;
        for (const YouTubeTitle& t : titleCache)
            if (t.url == url) return t.title;
        return {};
    }

    // Demande le titre d'un lien (une seule fois), pour l'afficher dans le menu.
    void RequestTitle(const std::wstring& url)
    {
        if (url.empty() || !KnownTitle(url).empty()) return;
        for (const YouTubeTitle& t : titleCache)
            if (t.url == url) return;  // deja demande
        titleCache.push_back(YouTubeTitle{url, {}});
        FetchYouTubeTitle(hwnd, WM_YT_TITLE, url);
    }

    // Donne un nom a une video de la liste qui n'en avait pas encore, et l'enregistre.
    void NameVideo(const std::wstring& url, const std::wstring& name)
    {
        if (name.empty()) return;
        if (video && playingVideo.url == url && playingVideo.name.empty()) playingVideo.name = name;
        for (Station& v : cfg.videos) {
            if (v.url == url && v.name.empty()) {
                v.name = name;
                SaveVideos(iniPath, cfg.videos);
            }
        }
    }

    void OnTitleFound(const YouTubeTitle& found)
    {
        for (YouTubeTitle& t : titleCache)
            if (t.url == found.url) t.title = found.title;
        NameVideo(found.url, found.title);
    }

    void OnClipboardChanged()
    {
        if (showVideos && HasYtDlp()) RequestTitle(ClipboardYouTubeUrl(hwnd));
    }

    // Ecoute une video, et la met en tete des dernieres videos de l'INI.
    void PlayVideo(Station v)
    {
        if (v.name.empty()) v.name = KnownTitle(v.url);
        for (size_t i = 0; i < cfg.videos.size(); ++i) {
            if (cfg.videos[i].url == v.url) {
                if (v.name.empty()) v.name = cfg.videos[i].name;
                cfg.videos.erase(cfg.videos.begin() + i);
                break;
            }
        }
        cfg.videos.insert(cfg.videos.begin(), v);
        if (cfg.videos.size() > kMaxVideos) cfg.videos.resize(kMaxVideos);
        if (!SaveVideos(iniPath, cfg.videos))
            tray.Balloon(L"MicroRadio", L"Impossible d'enregistrer la vidéo dans " + iniPath, NIIF_WARNING);
        if (on) player.Stop();
        video = true;
        playingVideo = v;
        stationName.clear();
        TurnOn();
    }

    void ToggleShowVideos()
    {
        showVideos = !showVideos;
        SaveShowVideos(showVideos);
    }

    void StartYtDlpDownload()
    {
        if (downloading || HasYtDlp()) return;
        downloading = true;
        tray.Balloon(L"MicroRadio", L"Téléchargement de yt-dlp en cours…", NIIF_INFO);
        DownloadYtDlp(hwnd, WM_YTDLP);
    }

    void OnYtDlpDownloaded(bool ok)
    {
        downloading = false;
        if (ok) tray.Balloon(L"MicroRadio", L"yt-dlp est installé : vous pouvez écouter des vidéos YouTube.", NIIF_INFO);
        else tray.Balloon(L"MicroRadio", L"Le téléchargement de yt-dlp a échoué.", NIIF_WARNING);
    }

    // Les verifications iTunes peuvent revenir dans le desordre : on range par heure de
    // passage plutot que d'inserer en tete.
    void AddToHistory(const std::wstring& t, const std::wstring& time)
    {
        if (t.empty()) return;
        for (size_t i = 0; i < history.size(); ++i) {
            if (history[i].title == t) {
                if (history[i].time >= time) return;  // deja la, a une heure plus recente
                history.erase(history.begin() + i);
                break;
            }
        }
        size_t at = 0;
        while (at < history.size() && history[at].time > time) ++at;
        if (at >= kMaxHistory) return;  // plus ancien que tout l'historique garde
        history.insert(history.begin() + at, HistoryEntry{time, t});
        if (history.size() > kMaxHistory) history.resize(kMaxHistory);
        SaveHistory(history);
    }

    const Station& Current() const { return video ? playingVideo : cfg.stations[current]; }

    std::wstring DisplayName() const
    {
        if (!Current().name.empty()) return Current().name;
        if (!stationName.empty()) return stationName;
        return StationLabel(Current());
    }

    void UpdateTip()
    {
        std::wstring tip = DisplayName();
        if (!on) {
            tip += finished ? L"\n(terminée)" : L"\n(arrêtée)";
        } else if (status == PlayerEventType::Connecting) {
            tip += L"\nConnexion…";
        } else if (status == PlayerEventType::Error) {
            tip += L"\nReconnexion… (" + error + L")";
        } else if (!title.empty() && title != DisplayName()) {
            tip += L"\n♪ " + title;
        }
        tray.SetTip(Ellipsize(tip, kMaxTip));
    }

    void StartPlayer()
    {
        const Station& s = Current();
        // Volume fixe au premier lancement de la lecture ; ensuite on n'y touche plus.
        float volume = volumeSet ? -1.0f : kVolume;
        volumeSet = true;
        player.Start(hwnd, WM_PLAYER, WideToUtf8(s.url), volume,
                     WideToUtf8(s.metadataUrl), WideToUtf8(s.metadataField));
    }

    void TurnOn()
    {
        on = true;
        finished = false;
        status = PlayerEventType::Connecting;
        everPlayed = errorShown = false;
        title.clear();
        tray.SetIcon(iconOn);
        UpdateTip();
        StartPlayer();
    }

    // Au reveil de la mise en veille, la connexion est morte : on la refait tout de suite
    // plutot que d'attendre le delai de coupure. Pas de bulle d'erreur si le reseau tarde.
    void Reconnect()
    {
        if (!on) return;
        status = PlayerEventType::Connecting;
        UpdateTip();
        StartPlayer();
    }

    void SelectStation(size_t index)
    {
        if (index >= cfg.stations.size() || (index == current && on && !video)) return;
        if (on) player.Stop();
        current = index;
        video = false;
        SaveLastStation(Current());
        stationName.clear();
        TurnOn();
    }

    static void SearchYouTube(const std::wstring& query)
    {
        if (query.empty()) return;
        std::wstring url = L"https://www.youtube.com/results?search_query=" + UrlEncode(query);
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    void TurnOff()
    {
        on = false;
        player.Stop();
        title.clear();
        tray.SetIcon(iconOff);
        UpdateTip();
    }

    void OnPlayerEvent(const PlayerEvent& ev)
    {
        if (!on || ev.session != player.Session()) return;  // evenement d'une lecture precedente
        switch (ev.type) {
        case PlayerEventType::Connecting:
            if (status != PlayerEventType::Error) status = ev.type;
            break;
        case PlayerEventType::Playing:
            status = ev.type;
            everPlayed = true;
            break;
        case PlayerEventType::Error:
            status = ev.type;
            error = ev.text;
            // On ne previent qu'une fois, et seulement si la radio n'a jamais pu demarrer.
            if (!everPlayed && !errorShown) {
                tray.Balloon(DisplayName(), L"Lecture impossible : " + ev.text, NIIF_WARNING);
                errorShown = true;
            }
            break;
        case PlayerEventType::Title:
            title = ev.text;
            if (video) {
                AddToHistory(title, Now());  // titre de la video, tel quel
                NameVideo(playingVideo.url, title);
            } else if (!title.empty()) {
                CheckSong(hwnd, WM_SONG, title, Now());  // historique : chansons seulement
            }
            break;
        case PlayerEventType::StationName:
            stationName = ev.text;
            break;
        case PlayerEventType::Ended:
            TurnOff();
            finished = true;
            break;
        }
        UpdateTip();
    }

    // Sous-menu des videos : [video du presse-papiers] / dernieres videos ; sans yt-dlp,
    // une seule ligne qui propose de le telecharger.
    HMENU VideosMenu()
    {
        HMENU sub = CreatePopupMenu();
        menuClipUrl.clear();
        menuVideos.clear();
        if (!HasYtDlp()) {
            if (downloading) AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, L"Téléchargement de yt-dlp…");
            else AppendMenuW(sub, MF_STRING, ID_YTDLP_DOWNLOAD, L"Nécessite yt-dlp : cliquer pour le télécharger");
            return sub;
        }
        menuVideos = cfg.videos;
        std::wstring clip = ClipboardYouTubeUrl(hwnd);
        bool known = false;
        for (const Station& v : menuVideos) known = known || v.url == clip;
        if (!clip.empty() && !known) {  // deja dans la liste : pas de doublon
            menuClipUrl = clip;
            RequestTitle(clip);
            std::wstring name = KnownTitle(clip);
            if (name.empty()) name = L"Vidéo du presse-papiers";
            std::wstring label = MenuText(Ellipsize(name, kMaxMenuTitle)) + L"\tpresse-papiers";
            AppendMenuW(sub, MF_STRING, ID_VIDEO_CLIPBOARD, label.c_str());
            if (!menuVideos.empty()) AppendMenuW(sub, MF_SEPARATOR, 0, nullptr);
        }
        for (size_t i = 0; i < menuVideos.size(); ++i) {
            const Station& v = menuVideos[i];
            std::wstring label = MenuText(Ellipsize(v.name.empty() ? v.url : v.name, kMaxMenuTitle));
            AppendMenuW(sub, MF_STRING, ID_VIDEO_FIRST + i, label.c_str());
            if (video && menuVideos[i].url == playingVideo.url)
                CheckMenuRadioItem(sub, ID_VIDEO_FIRST + (UINT)i, ID_VIDEO_FIRST + (UINT)i, ID_VIDEO_FIRST + (UINT)i, MF_BYCOMMAND);
        }
        if (menuClipUrl.empty() && menuVideos.empty())
            AppendMenuW(sub, MF_STRING | MF_GRAYED, 0, L"Copiez un lien YouTube pour l'écouter ici");
        return sub;
    }

    void PlayMenuVideo(UINT id)
    {
        if (id == ID_VIDEO_CLIPBOARD && !menuClipUrl.empty()) {
            Station v;
            v.url = menuClipUrl;
            PlayVideo(v);
        } else if (id >= ID_VIDEO_FIRST && id - ID_VIDEO_FIRST < menuVideos.size()) {
            PlayVideo(menuVideos[id - ID_VIDEO_FIRST]);
        }
    }

    // Menu : [titre en cours -> YouTube] / [derniers titres] / [videos YouTube] /
    //        [radios si plusieurs] / Afficher les videos YouTube / Quitter
    void ShowMenu()
    {
        HMENU menu = CreatePopupMenu();
        menuTitle = on && status == PlayerEventType::Playing ? title : std::wstring();
        menuHistory = history;  // le menu est modal : l'historique peut changer pendant ce temps
        if (!menuTitle.empty()) {
            std::wstring label = L"♪ " + MenuText(Ellipsize(menuTitle, kMaxMenuTitle)) + L"\tYouTube";
            AppendMenuW(menu, MF_STRING, ID_SEARCH, label.c_str());
            SetMenuDefaultItem(menu, ID_SEARCH, FALSE);  // en gras
        }
        if (!menuHistory.empty()) {
            HMENU sub = CreatePopupMenu();
            for (size_t i = 0; i < menuHistory.size(); ++i) {
                std::wstring label = MenuText(Ellipsize(menuHistory[i].title, kMaxMenuTitle)) + L"\t" + ShortTime(menuHistory[i].time);
                AppendMenuW(sub, MF_STRING, ID_HISTORY_FIRST + i, label.c_str());
            }
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, L"Derniers titres");  // detruit avec le menu
        }
        if (showVideos) AppendMenuW(menu, MF_POPUP, (UINT_PTR)VideosMenu(), L"Vidéos YouTube");
        if (!menuTitle.empty() || !menuHistory.empty() || showVideos) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (cfg.stations.size() > 1 || video) {
            for (size_t i = 0; i < cfg.stations.size(); ++i)
                AppendMenuW(menu, MF_STRING, ID_STATION_FIRST + i, MenuText(StationLabel(cfg.stations[i])).c_str());
            if (!video)
                CheckMenuRadioItem(menu, ID_STATION_FIRST, ID_STATION_FIRST + (UINT)cfg.stations.size() - 1,
                                   ID_STATION_FIRST + (UINT)current, MF_BYCOMMAND);
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
        AppendMenuW(menu, MF_STRING | (showVideos ? MF_CHECKED : 0), ID_SHOW_VIDEOS, L"Afficher les vidéos YouTube");
        AppendMenuW(menu, MF_STRING, ID_QUIT, L"Quitter");
        POINT pt;
        GetCursorPos(&pt);
        SetForegroundWindow(hwnd);  // sinon le menu ne se ferme pas en cliquant ailleurs
        UINT align = GetSystemMetrics(SM_MENUDROPALIGNMENT) ? TPM_RIGHTALIGN : TPM_LEFTALIGN;
        TrackPopupMenu(menu, align | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
    }

    void Shutdown()
    {
        player.Stop(2000);  // laisse la sortie audio se fermer proprement, sans bloquer
        tray.Remove();
    }
};

App g_app;

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
    case WM_TRAY:
        switch (LOWORD(lParam)) {
        case NIN_SELECT:
        case NIN_KEYSELECT:
            if (g_app.on) g_app.TurnOff();
            else g_app.TurnOn();
            break;
        case WM_CONTEXTMENU:
            g_app.ShowMenu();
            break;
        }
        return 0;
    case WM_PLAYER: {
        PlayerEvent* ev = reinterpret_cast<PlayerEvent*>(lParam);
        g_app.OnPlayerEvent(*ev);
        delete ev;
        return 0;
    }
    case WM_SONG: {
        SongCheck* check = reinterpret_cast<SongCheck*>(lParam);
        if (check->song) g_app.AddToHistory(check->title, check->time);
        delete check;
        return 0;
    }
    case WM_YT_TITLE: {
        YouTubeTitle* found = reinterpret_cast<YouTubeTitle*>(lParam);
        g_app.OnTitleFound(*found);
        delete found;
        return 0;
    }
    case WM_YTDLP: {
        YtDlpDownload* result = reinterpret_cast<YtDlpDownload*>(lParam);
        g_app.OnYtDlpDownloaded(result->ok);
        delete result;
        return 0;
    }
    case WM_CLIPBOARDUPDATE:
        g_app.OnClipboardChanged();  // titre cherche d'avance, pret a l'ouverture du menu
        return 0;
    case WM_COMMAND: {
        UINT id = LOWORD(wParam);
        if (id == ID_QUIT) DestroyWindow(hwnd);
        else if (id == ID_SEARCH) g_app.SearchYouTube(g_app.menuTitle);
        else if (id >= ID_HISTORY_FIRST && id < ID_HISTORY_FIRST + g_app.menuHistory.size())
            g_app.SearchYouTube(g_app.menuHistory[id - ID_HISTORY_FIRST].title);
        else if (id >= ID_STATION_FIRST && id < ID_STATION_FIRST + kMaxStations)
            g_app.SelectStation(id - ID_STATION_FIRST);
        else if (id == ID_VIDEO_CLIPBOARD || (id >= ID_VIDEO_FIRST && id < ID_VIDEO_FIRST + kMaxVideos))
            g_app.PlayMenuVideo(id);
        else if (id == ID_SHOW_VIDEOS) g_app.ToggleShowVideos();
        else if (id == ID_YTDLP_DOWNLOAD) g_app.StartYtDlpDownload();
        return 0;
    }
    case WM_POWERBROADCAST:
        if (wParam == PBT_APMRESUMEAUTOMATIC) g_app.Reconnect();
        return TRUE;
    case WM_ENDSESSION:
        if (wParam) g_app.Shutdown();
        return 0;
    case WM_DESTROY:
        g_app.Shutdown();
        PostQuitMessage(0);
        return 0;
    default:
        if (msg == g_app.taskbarCreated && msg != 0) {
            g_app.tray.Readd();
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

HICON LoadTrayIcon(HINSTANCE inst, int id)
{
    return (HICON)LoadImageW(inst, MAKEINTRESOURCEW(id), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                             GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, LPWSTR, int)
{
    HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\MicroRadio.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    std::wstring& iniPath = g_app.iniPath;
    ConfigResult loaded = LoadConfig(g_app.cfg, iniPath);
    if (g_app.cfg.stations.empty()) {
        std::wstring msg = L"Aucune radio (Url=) dans :\n" + iniPath;
        MessageBoxW(nullptr, msg.c_str(), L"MicroRadio", MB_ICONERROR);
        return 1;
    }
    g_app.current = LoadLastStation(g_app.cfg);
    g_app.history = LoadHistory();
    g_app.showVideos = LoadShowVideos();

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"MicroRadio";
    RegisterClassExW(&wc);
    g_app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_app.hwnd = CreateWindowExW(0, wc.lpszClassName, L"MicroRadio", 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
    AddClipboardFormatListener(g_app.hwnd);

    g_app.iconOn = LoadTrayIcon(inst, IDI_ON);
    g_app.iconOff = LoadTrayIcon(inst, IDI_OFF);
    g_app.tray.Add(g_app.hwnd, WM_TRAY, g_app.iconOn, g_app.DisplayName());
    if (loaded == ConfigResult::Created)
        g_app.tray.Balloon(L"MicroRadio", L"Fichier de configuration créé :\n" + iniPath, NIIF_INFO);
    else if (loaded == ConfigResult::Error)
        g_app.tray.Balloon(L"MicroRadio", L"Impossible de lire " + iniPath + L"\nRadio par défaut utilisée.", NIIF_WARNING);

    g_app.TurnOn();

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    ReleaseMutex(mutex);
    CloseHandle(mutex);
    return 0;
}
