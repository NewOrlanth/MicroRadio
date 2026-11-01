// Test console du Player : affiche les evenements que recevrait l'infobulle.
// Usage : player_test.exe <url> [secondes] [metadataUrl metadataField]
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/player.h"
#include "../src/util.h"

static const UINT WM_PLAYER = WM_APP + 2;
// Dans l'ordre de PlayerEventType.
static const char* kNames[] = {"Connexion", "Lecture", "Erreur", "Titre", "Station", "Fin"};

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PLAYER) {
        PlayerEvent* ev = reinterpret_cast<PlayerEvent*>(l);
        printf("[%6.1f s] %-9s %s\n", GetTickCount() / 1000.0 - *(double*)GetWindowLongPtrW(h, GWLP_USERDATA),
               kNames[(int)ev->type], WideToUtf8(ev->text).c_str());
        fflush(stdout);
        delete ev;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: player_test <url> [secondes]\n");
        return 1;
    }
    SetConsoleOutputCP(CP_UTF8);
    double seconds = argc > 2 ? atof(argv[2]) : 15;
    WNDCLASSW wc = {};
    wc.lpfnWndProc = Proc;
    wc.lpszClassName = L"PlayerTest";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    double start = GetTickCount() / 1000.0;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)&start);

    Player player;
    player.Start(hwnd, WM_PLAYER, argv[1], 0.3f, argc > 4 ? argv[3] : "", argc > 4 ? argv[4] : "");
    UINT_PTR timer = SetTimer(nullptr, 0, (UINT)(seconds * 1000), nullptr);
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER && msg.wParam == timer) break;
        DispatchMessageW(&msg);
    }
    DWORD t = GetTickCount();
    player.Stop();
    printf("Arret en %lu ms\n", GetTickCount() - t);
    return 0;
}
