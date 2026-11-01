#include "json_path.h"
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

struct Reader {
    const char* p;
    const char* end;

    void SkipWs()
    {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p;
    }

    static void AppendUtf8(std::string& s, unsigned cp)
    {
        if (cp < 0x80) {
            s += (char)cp;
        } else if (cp < 0x800) {
            s += (char)(0xC0 | (cp >> 6));
            s += (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += (char)(0xE0 | (cp >> 12));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        } else {
            s += (char)(0xF0 | (cp >> 18));
            s += (char)(0x80 | ((cp >> 12) & 0x3F));
            s += (char)(0x80 | ((cp >> 6) & 0x3F));
            s += (char)(0x80 | (cp & 0x3F));
        }
    }

    bool Hex4(unsigned& v)
    {
        if (end - p < 4) return false;
        char buf[5] = {p[0], p[1], p[2], p[3], 0};
        char* stop = nullptr;
        v = (unsigned)strtoul(buf, &stop, 16);
        if (stop != buf + 4) return false;
        p += 4;
        return true;
    }

    // p pointe sur le guillemet ouvrant.
    bool String(std::string* out)
    {
        ++p;
        while (p < end && *p != '"') {
            if (*p != '\\') {
                if (out) *out += *p;
                ++p;
                continue;
            }
            if (++p >= end) return false;
            char c = *p++;
            if (c == 'u') {
                unsigned cp;
                if (!Hex4(cp)) return false;
                if (cp >= 0xD800 && cp < 0xE000) {
                    // Paire de substitution UTF-16 : moitie haute puis \u de la moitie basse.
                    // Une moitie seule donne le caractere de remplacement (pas d'UTF-8 invalide).
                    const char* next = p;
                    unsigned lo = 0;
                    if (cp < 0xDC00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u' && (p += 2, Hex4(lo)) &&
                        lo >= 0xDC00 && lo < 0xE000) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else {
                        p = next;  // ce qui suit est lu normalement
                        cp = 0xFFFD;
                    }
                }
                if (out) AppendUtf8(*out, cp);
            } else if (out) {
                switch (c) {
                case 'n': *out += '\n'; break;
                case 't': *out += '\t'; break;
                case 'r': *out += '\r'; break;
                case 'b': *out += '\b'; break;
                case 'f': *out += '\f'; break;
                default: *out += c; break;  // " \ /
                }
            }
        }
        if (p >= end) return false;
        ++p;
        return true;
    }

    bool Skip()
    {
        SkipWs();
        if (p >= end) return false;
        if (*p == '"') return String(nullptr);
        if (*p == '{' || *p == '[') {
            int depth = 0;
            while (p < end) {
                if (*p == '"') {
                    if (!String(nullptr)) return false;
                    continue;
                }
                if (*p == '{' || *p == '[') ++depth;
                else if (*p == '}' || *p == ']') {
                    if (--depth == 0) {
                        ++p;
                        return true;
                    }
                }
                ++p;
            }
            return false;
        }
        while (p < end && !strchr(",}] \t\r\n", *p)) ++p;
        return true;
    }

    bool Find(const std::vector<std::string>& path, size_t i, std::string& out)
    {
        SkipWs();
        if (p >= end) return false;
        if (i == path.size()) {
            if (*p == '"') return String(&out);
            if (*p == '{' || *p == '[') return false;
            const char* start = p;
            Skip();
            out.assign(start, p - start);
            return out != "null";
        }
        if (*p == '{') {
            ++p;
            for (;;) {
                SkipWs();
                if (p >= end || *p == '}') return false;
                std::string key;
                if (*p != '"' || !String(&key)) return false;
                SkipWs();
                if (p >= end || *p != ':') return false;
                ++p;
                if (key == path[i]) return Find(path, i + 1, out);
                if (!Skip()) return false;
                SkipWs();
                if (p < end && *p == ',') ++p;
            }
        }
        if (*p == '[') {
            ++p;
            char* stop = nullptr;
            long want = strtol(path[i].c_str(), &stop, 10);
            if (*stop || want < 0) return false;  // "x" n'est pas un index de tableau
            for (long index = 0;; ++index) {
                SkipWs();
                if (p >= end || *p == ']') return false;
                if (index == want) return Find(path, i + 1, out);
                if (!Skip()) return false;
                SkipWs();
                if (p < end && *p == ',') ++p;
            }
        }
        return false;
    }
};

}  // namespace

bool JsonGet(const std::string& json, const std::string& path, std::string& out)
{
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= path.size()) {
        size_t dot = path.find('.', pos);
        if (dot == std::string::npos) dot = path.size();
        if (dot > pos) parts.push_back(path.substr(pos, dot - pos));
        pos = dot + 1;
    }
    out.clear();
    Reader r = {json.data(), json.data() + json.size()};
    return r.Find(parts, 0, out);
}
