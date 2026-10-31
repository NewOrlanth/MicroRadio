#pragma once
#include <string>

// Telecharge un petit document texte (HTTP/HTTPS via FFmpeg). interrupt(opaque) != 0 annule.
bool ReadUrlText(const std::string& url, int (*interrupt)(void*), void* opaque, std::string& out);

// Si l'URL designe une liste .pls ou .m3u, la telecharge et renvoie la premiere URL de flux.
// Sinon (ou si c'est en fait une liste HLS), renvoie l'URL telle quelle.
std::string ResolvePlaylist(const std::string& url, int (*interrupt)(void*), void* opaque);
