#pragma once
#include <windows.h>
#include <string>

// Resultat envoye a la fenetre par PostMessage (lParam). Le destinataire le libere avec delete.
struct SongCheck {
    std::wstring title;
    std::wstring time;
    bool song;
};

// Decide, dans un thread, si un titre est une vraie chanson (pour l'historique), quelle
// que soit la radio : il faut "Artiste - Titre", et que la recherche iTunes connaisse
// ce titre de cet artiste. Les slogans, emissions, jingles, pubs et sketchs echouent.
// Si iTunes ne repond pas, un titre avec un artiste est accepte.
void CheckSong(HWND notify, UINT msg, const std::wstring& title, const std::wstring& time);
