#pragma once
#include <string>
#include <vector>

struct Station {
    std::wstring name;           // vide : nom envoye par la radio
    std::wstring url;
    std::wstring metadataUrl;    // API JSON du titre en cours (optionnelle)
    std::wstring metadataField;  // chemin du titre dans le JSON, ex. now.secondLine
};

const size_t kMaxStations = 10;
const size_t kMaxVideos = 5;

struct HistoryEntry {
    std::wstring time;  // "AAAA-MM-JJ HH:MM:SS" (anciennes entrees : sans les secondes)
    std::wstring title;
};

// Etat garde entre deux lancements, dans la section [MicroRadio] de l'INI : rien dans le
// registre ni ailleurs dans le systeme.
struct AppState {
    std::wstring lastStation;           // Url de la derniere radio choisie
    bool showVideos = true;             // sous-menu des videos YouTube affiche
    std::vector<HistoryEntry> history;  // derniers titres, le plus recent en tete
};

struct Config {
    std::vector<Station> stations;  // dans l'ordre du fichier, sans Url ignorees
    std::vector<Station> videos;    // sections [VideoN] : liens YouTube, le plus recent en tete
    AppState state;                 // section [MicroRadio]
};

enum class ConfigResult { Loaded, Created, Error };

// Lit MicroRadio.ini a cote de l'exe (une section par radio, [VideoN] pour les videos,
// [MicroRadio] pour l'etat). Le cree avec des valeurs par defaut s'il n'existe pas.
ConfigResult LoadConfig(Config& cfg, std::wstring& path);

// Remplace les sections ecrites par MicroRadio ([VideoN] et [MicroRadio]) par celles de cfg.
// Le fichier est relu juste avant : le reste, modifie a la main, est garde tel quel.
bool SaveConfig(const std::wstring& path, const Config& cfg);

// Fonctions sans fichier, utilisees par les deux precedentes (et les tests).
void ParseConfig(const std::wstring& text, Config& cfg);
std::wstring ReplaceManaged(const std::wstring& text, const Config& cfg);
