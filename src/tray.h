#pragma once
#include <windows.h>
#include <shellapi.h>
#include <string>

// Icone dans la zone de notification de la barre des taches.
class TrayIcon {
public:
    bool Add(HWND hwnd, UINT callbackMsg, HICON icon, const std::wstring& tip);
    bool Readd();  // apres un redemarrage de l'Explorateur
    void SetIcon(HICON icon);
    void SetTip(const std::wstring& tip);
    void Balloon(const std::wstring& title, const std::wstring& text, DWORD flags);
    void Remove();

private:
    NOTIFYICONDATAW nid_ = {};
    bool added_ = false;
};
