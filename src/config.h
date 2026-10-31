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

struct Config {
    std::vector<Station> stations;  // dans l'ordre du fichier, sans Url ignorees
};

enum class ConfigResult { Loaded, Created, Error };

// Lit MicroRadio.ini a cote de l'exe (une section par radio). Le cree avec des valeurs
// par defaut s'il n'existe pas.
ConfigResult LoadConfig(Config& cfg, std::wstring& path);
