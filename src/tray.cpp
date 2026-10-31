#include "tray.h"

bool TrayIcon::Add(HWND hwnd, UINT callbackMsg, HICON icon, const std::wstring& tip)
{
    nid_.cbSize = sizeof nid_;
    nid_.hWnd = hwnd;
    nid_.uID = 1;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    nid_.uCallbackMessage = callbackMsg;
    nid_.hIcon = icon;
    lstrcpynW(nid_.szTip, tip.c_str(), ARRAYSIZE(nid_.szTip));
    return Readd();
}

bool TrayIcon::Readd()
{
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    added_ = Shell_NotifyIconW(NIM_ADD, &nid_) != FALSE;
    if (added_) {
        nid_.uVersion = NOTIFYICON_VERSION_4;
        Shell_NotifyIconW(NIM_SETVERSION, &nid_);
    }
    return added_;
}

void TrayIcon::SetIcon(HICON icon)
{
    nid_.hIcon = icon;
    nid_.uFlags = NIF_ICON | NIF_SHOWTIP;
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayIcon::SetTip(const std::wstring& tip)
{
    lstrcpynW(nid_.szTip, tip.c_str(), ARRAYSIZE(nid_.szTip));
    nid_.uFlags = NIF_TIP | NIF_SHOWTIP;
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayIcon::Balloon(const std::wstring& title, const std::wstring& text, DWORD flags)
{
    nid_.uFlags = NIF_INFO | NIF_SHOWTIP;
    lstrcpynW(nid_.szInfoTitle, title.c_str(), ARRAYSIZE(nid_.szInfoTitle));
    lstrcpynW(nid_.szInfo, text.c_str(), ARRAYSIZE(nid_.szInfo));
    nid_.dwInfoFlags = flags;
    if (added_) Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void TrayIcon::Remove()
{
    if (added_) Shell_NotifyIconW(NIM_DELETE, &nid_);
    added_ = false;
}
