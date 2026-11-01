#pragma once
#include <string>

// Telecharge un petit document texte (HTTP/HTTPS via FFmpeg). interrupt(opaque) != 0 annule.
bool ReadUrlText(const std::string& url, int (*interrupt)(void*), void* opaque, std::string& out);

// Telecharge url dans le fichier path (cree ou remplace), maxSize octets au plus. Rien
// d'autre n'est ecrit sur le disque (pas de cache Internet de Windows). Faux en cas
// d'erreur : le fichier est alors supprime.
bool DownloadFile(const std::string& url, const std::wstring& path, long long maxSize, int (*interrupt)(void*),
                  void* opaque);

// Si l'URL designe une liste .pls ou .m3u, la telecharge et renvoie la premiere URL de flux.
// Sinon (ou si c'est en fait une liste HLS), renvoie l'URL telle quelle.
std::string ResolvePlaylist(const std::string& url, int (*interrupt)(void*), void* opaque);

// Premiere URL http(s) d'une liste .pls ou .m3u deja telechargee ; vide s'il n'y en a pas
// ou si c'est une liste HLS.
std::string PlaylistFirstUrl(const std::string& text);
