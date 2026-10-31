// MicroRadio : lecteur de webradio dans la barre des taches.
#include <windows.h>
#include <shellapi.h>
#include "config.h"
#include "player.h"
#include "resource.h"
#include "tray.h"
#include "util.h"

namespace {

const UINT WM_TRAY = WM_APP + 1;
const UINT WM_PLAYER = WM_APP + 2;
const size_t kMaxTip = 127;       // limite Windows de l'infobulle (128 avec le zero final)
const size_t kMaxMenuTitle = 70;  // longueur max du titre dans le menu
const size_t kMaxHistory = 10;    // derniers titres retenus
const float kVolume = 0.8f;       // volume au lancement, ensuite celui du melangeur de Windows
const wchar_t kRegKey[] = L"Software\\MicroRadio";
const wchar_t kRegLastStation[] = L"LastStation";  // Url de la derniere radio choisie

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

// Heure courante, ex. "21:45".
std::wstring Now()
{
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t buf[8];
    wsprintfW(buf, L"%02u:%02u", t.wHour, t.wMinute);
    return buf;
}

struct HistoryEntry {
    std::wstring time;
    std::wstring title;
};

std::wstring Ellipsize(std::wstring s, size_t max)
{
    if (s.size() > max) {
        s.resize(max - 1);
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

// Encodage pour une URL (UTF-8, espaces en +).
std::wstring UrlEncode(const std::wstring& s)
{
    static const wchar_t kHex[] = L"0123456789ABCDEF";
    std::wstring out;
    for (unsigned char c : WideToUtf8(s)) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out += (wchar_t)c;
        } else if (c == ' ') {
            out += L'+';
        } else {
            out += L'%';
            out += kHex[c >> 4];
            out += kHex[c & 15];
        }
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
    size_t current = 0;  // radio choisie
    bool volumeSet = false;  // kVolume deja applique
    TrayIcon tray;
    Player player;
    HICON iconOn = nullptr;
    HICON iconOff = nullptr;

    bool on = false;
    PlayerEventType status = PlayerEventType::Connecting;
    bool everPlayed = false;
    bool errorShown = false;
    std::wstring stationName;
    std::wstring title;
    std::wstring menuTitle;  // titre au moment de l'ouverture du menu
    std::wstring error;
    std::vector<HistoryEntry> history;      // derniers titres, le plus recent en tete
    std::vector<HistoryEntry> menuHistory;  // copie au moment de l'ouverture du menu

    void AddToHistory(const std::wstring& t)
    {
        if (t.empty() || (!history.empty() && history[0].title == t)) return;
        for (size_t i = 0; i < history.size(); ++i) {
            if (history[i].title == t) {
                history.erase(history.begin() + i);
                break;
            }
        }
        history.insert(history.begin(), HistoryEntry{Now(), t});
        if (history.size() > kMaxHistory) history.resize(kMaxHistory);
    }

    const Station& Current() const { return cfg.stations[current]; }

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
            tip += L"\n(arrêtée)";
        } else if (status == PlayerEventType::Connecting) {
            tip += L"\nConnexion…";
        } else if (status == PlayerEventType::Error) {
            tip += L"\nReconnexion… (" + error + L")";
        } else if (!title.empty()) {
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
        if (index >= cfg.stations.size() || (index == current && on)) return;
        if (on) player.Stop();
        current = index;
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
            AddToHistory(title);
            break;
        case PlayerEventType::StationName:
            stationName = ev.text;
            break;
        }
        UpdateTip();
    }

    // Menu : [titre en cours -> YouTube] / [derniers titres] / [radios si plusieurs] / Quitter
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
                std::wstring label = MenuText(Ellipsize(menuHistory[i].title, kMaxMenuTitle)) + L"\t" + menuHistory[i].time;
                AppendMenuW(sub, MF_STRING, ID_HISTORY_FIRST + i, label.c_str());
            }
            AppendMenuW(menu, MF_POPUP, (UINT_PTR)sub, L"Derniers titres");  // detruit avec le menu
        }
        if (!menuTitle.empty() || !menuHistory.empty()) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        if (cfg.stations.size() > 1) {
            for (size_t i = 0; i < cfg.stations.size(); ++i)
                AppendMenuW(menu, MF_STRING, ID_STATION_FIRST + i, MenuText(StationLabel(cfg.stations[i])).c_str());
            CheckMenuRadioItem(menu, ID_STATION_FIRST, ID_STATION_FIRST + (UINT)cfg.stations.size() - 1,
                               ID_STATION_FIRST + (UINT)current, MF_BYCOMMAND);
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        }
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
    case WM_COMMAND: {
        UINT id = LOWORD(wParam);
        if (id == ID_QUIT) DestroyWindow(hwnd);
        else if (id == ID_SEARCH) g_app.SearchYouTube(g_app.menuTitle);
        else if (id >= ID_HISTORY_FIRST && id < ID_HISTORY_FIRST + g_app.menuHistory.size())
            g_app.SearchYouTube(g_app.menuHistory[id - ID_HISTORY_FIRST].title);
        else if (id >= ID_STATION_FIRST && id < ID_STATION_FIRST + kMaxStations)
            g_app.SelectStation(id - ID_STATION_FIRST);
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

    std::wstring iniPath;
    ConfigResult loaded = LoadConfig(g_app.cfg, iniPath);
    if (g_app.cfg.stations.empty()) {
        std::wstring msg = L"Aucune radio (Url=) dans :\n" + iniPath;
        MessageBoxW(nullptr, msg.c_str(), L"MicroRadio", MB_ICONERROR);
        return 1;
    }
    g_app.current = LoadLastStation(g_app.cfg);

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.lpszClassName = L"MicroRadio";
    RegisterClassExW(&wc);
    g_app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    g_app.hwnd = CreateWindowExW(0, wc.lpszClassName, L"MicroRadio", 0, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);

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
