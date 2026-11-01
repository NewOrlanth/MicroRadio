#pragma once
#include <windows.h>
#include <shellapi.h>
#include <string>

// Icone dans la zone de notification de la barre des taches. Volontairement sans bulles
// (NIF_INFO) : Windows les change en notifications et inscrit alors l'appli dans le
// registre (HKCU\Software\Classes\AppUserModelId\NotifyIconGeneratedAumid_...).
class TrayIcon {
public:
    bool Add(HWND hwnd, UINT callbackMsg, HICON icon, const std::wstring& tip);
    bool Readd();  // apres un redemarrage de l'Explorateur
    void SetIcon(HICON icon);
    void SetTip(const std::wstring& tip);
    void Remove();

private:
    NOTIFYICONDATAW nid_ = {};
    bool added_ = false;
};
