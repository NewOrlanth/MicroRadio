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

struct Config {
    std::vector<Station> stations;  // dans l'ordre du fichier, sans Url ignorees
    std::vector<Station> videos;    // sections [VideoN] : liens YouTube, le plus recent en tete
};

enum class ConfigResult { Loaded, Created, Error };

// Lit MicroRadio.ini a cote de l'exe (une section par radio, [VideoN] pour les videos).
// Le cree avec des valeurs par defaut s'il n'existe pas.
ConfigResult LoadConfig(Config& cfg, std::wstring& path);

// Remplace les sections [VideoN] du fichier par videos ; le reste est garde tel quel.
bool SaveVideos(const std::wstring& path, const std::vector<Station>& videos);

// Fonctions sans fichier, utilisees par les deux precedentes (et les tests).
void ParseConfig(const std::wstring& text, Config& cfg);
std::wstring ReplaceVideos(const std::wstring& text, const std::vector<Station>& videos);
