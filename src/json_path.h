#pragma once
#include <string>

// Extrait d'un document JSON la valeur designee par un chemin du type "now.secondLine"
// ou "items.0.title" (index numerique pour les tableaux). Les chaines sont renvoyees
// decodees en UTF-8, les nombres et litteraux tels quels. Faux si absent ou si c'est
// un objet ou un tableau.
bool JsonGet(const std::string& json, const std::string& path, std::string& out);
