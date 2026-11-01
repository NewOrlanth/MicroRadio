#pragma once
#include <windows.h>
#include <string>

// Lecture de YouTube (audio seulement) grace a yt-dlp.exe, a poser a cote de MicroRadio.exe.

// Lien vers YouTube (youtube.com, youtu.be, music.youtube.com...) ?
bool IsYouTubeUrl(const std::wstring& url);
// Forme unique d'un lien video ("https://www.youtube.com/watch?v=ID"), pour reconnaitre
// une video deja connue. Un lien sans identifiant (ex. chaine/live) est garde tel quel.
std::wstring CanonicalYouTubeUrl(const std::wstring& url);

std::wstring YtDlpPath();
bool HasYtDlp();

// Lance yt-dlp : adresse du flux audio et titre de la video. Bloquant (quelques
// secondes) ; abandonne si stopEvent est signale.
bool ResolveYouTube(const std::string& url, HANDLE stopEvent, std::string& streamUrl,
                    std::string& title, std::wstring& error);

// Resultats envoyes a la fenetre par PostMessage (lParam), a liberer avec delete.
struct YouTubeTitle {
    std::wstring url;    // forme canonique
    std::wstring title;  // vide si introuvable
};
struct YtDlpDownload {
    bool ok;
};

// Titre d'une video (API oEmbed de YouTube, rapide), dans un thread.
void FetchYouTubeTitle(HWND notify, UINT msg, const std::wstring& url);
// Telecharge la derniere version de yt-dlp.exe a cote de l'exe, dans un thread.
void DownloadYtDlp(HWND notify, UINT msg);
