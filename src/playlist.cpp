#include "playlist.h"
#include <string.h>

extern "C" {
#include <libavformat/avio.h>
#include <libavutil/dict.h>
}

static bool EndsWith(const std::string& s, const char* suffix)
{
    size_t n = strlen(suffix);
    return s.size() >= n && _stricmp(s.c_str() + s.size() - n, suffix) == 0;
}

static bool IsStreamUrl(const std::string& s)
{
    return _strnicmp(s.c_str(), "http://", 7) == 0 || _strnicmp(s.c_str(), "https://", 8) == 0;
}

bool ReadUrlText(const std::string& url, int (*interrupt)(void*), void* opaque, std::string& out)
{
    AVIOInterruptCB cb = {interrupt, opaque};
    AVDictionary* opts = nullptr;
    av_dict_set(&opts, "rw_timeout", "15000000", 0);
    av_dict_set(&opts, "user_agent", "MicroRadio/1.0", 0);
    AVIOContext* io = nullptr;
    int r = avio_open2(&io, url.c_str(), AVIO_FLAG_READ, &cb, &opts);
    av_dict_free(&opts);
    if (r < 0) return false;

    out.clear();
    char buf[4096];
    while (out.size() < 262144) {
        int n = avio_read(io, (unsigned char*)buf, sizeof buf);
        if (n <= 0) break;
        out.append(buf, n);
    }
    avio_closep(&io);
    return !out.empty();
}

std::string ResolvePlaylist(const std::string& url, int (*interrupt)(void*), void* opaque)
{
    std::string path = url.substr(0, url.find_first_of("?#"));
    if (!EndsWith(path, ".pls") && !EndsWith(path, ".m3u")) return url;

    std::string text;
    if (!ReadUrlText(url, interrupt, opaque, text)) return url;
    if (text.find("#EXT-X-") != std::string::npos) return url;  // liste HLS : FFmpeg s'en charge

    size_t pos = 0;
    while (pos < text.size()) {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(pos, end - pos);
        pos = end + 1;
        size_t a = line.find_first_not_of(" \t\r");
        size_t b = line.find_last_not_of(" \t\r");
        if (a == std::string::npos) continue;
        line = line.substr(a, b - a + 1);
        if (_strnicmp(line.c_str(), "File", 4) == 0) {  // .pls : FileN=url
            size_t eq = line.find('=');
            if (eq != std::string::npos) line = line.substr(eq + 1);
        }
        if (IsStreamUrl(line)) return line;
    }
    return url;
}
