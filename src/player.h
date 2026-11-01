#pragma once
#include <windows.h>
#include <string>

// Ended : une video YouTube est arrivee a la fin (la lecture s'arrete).
enum class PlayerEventType { Connecting, Playing, Error, Title, StationName, Ended };

// Envoye a la fenetre par PostMessage (lParam). Le destinataire le libere avec delete.
struct PlayerEvent {
    unsigned session;
    PlayerEventType type;
    std::wstring text;
};

// Lecture d'un flux dans un thread : FFmpeg (reseau + decodage) -> WASAPI.
// Se reconnecte tout seul en cas de coupure.
// Si metaUrl est renseignee, le titre vient de cette API JSON (champ metaField)
// au lieu des metadonnees du flux.
class Player {
public:
    ~Player() { Stop(); }
    // volume : gain de 0 a 1 applique au son (le volume de Windows n'est pas modifie).
    void Start(HWND notify, UINT msg, const std::string& url, float volume,
               const std::string& metaUrl, const std::string& metaField);
    // Demande l'arret sans attendre : les threads finissent seuls (une resolution DNS
    // ne peut pas etre interrompue) et leurs evenements portent une ancienne session.
    // wait : attente maximale en ms, pour quitter proprement.
    void Stop(DWORD wait = 0);
    unsigned Session() const { return session_; }

private:
    struct Job;
    Job* job_ = nullptr;
    unsigned session_ = 0;
};
