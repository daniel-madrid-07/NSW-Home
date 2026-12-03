// Pictures for PC programs (see gameart.h).
#include "gameart.h"
#include "app.h"
#include "pchost.h"
#include "update.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <cwctype>
#include <map>

namespace art {

namespace {

using pchost::Exists;
using pchost::List;

std::wstring Slashed(std::wstring s) {
    for (wchar_t& c : s)
        if (c == L'/') c = L'\\';
    return s;
}

std::wstring LowerW(std::wstring s) {
    for (wchar_t& c : s) c = static_cast<wchar_t>(towlower(c));
    return s;
}

std::wstring Parent(const std::wstring& p) {
    const size_t cut = p.find_last_of(L"\\/");
    return cut == std::wstring::npos ? std::wstring() : p.substr(0, cut);
}

bool Read(const std::wstring& file, std::string& out, size_t most = 64u << 20) {
    out.clear();
    if (!pchost::ReadText(file, out)) return false;
    if (out.size() > most) out.clear();
    return !out.empty();
}

std::wstring Env(const wchar_t* name) {
    wchar_t buf[1024];
    const DWORD n = GetEnvironmentVariableW(name, buf, 1024);
    return n && n < 1024 ? std::wstring(buf, n) : std::wstring();
}

// ---- Steam's text files (appmanifest_*.acf) ---------------------------------
// "key" "value" pairs and "key" { ... } blocks. The first value each key has
// anywhere is kept: the ones wanted here are only ever at the top.
std::map<std::string, std::string> AcfValues(const std::string& text) {
    std::map<std::string, std::string> out;
    std::vector<std::string> tokens;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '{' || text[i] == '}') {
            tokens.push_back(std::string(1, text[i]));
        } else if (text[i] == '"') {
            std::string s;
            for (i++; i < text.size() && text[i] != '"'; i++) {
                if (text[i] == '\\' && i + 1 < text.size()) i++; // \\ and \" as written
                s += text[i];
            }
            tokens.push_back("\"" + s);
        }
    }
    for (size_t i = 0; i + 1 < tokens.size(); i++)
        if (tokens[i][0] == '"' && tokens[i + 1][0] == '"') {
            std::string key = tokens[i].substr(1);
            for (char& c : key) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            out.emplace(key, tokens[i + 1].substr(1));
            i++;
        }
    return out;
}

bool HasLibraryCache(const std::wstring& steam) {
    return !steam.empty() && Exists(steam + L"\\appcache\\librarycache");
}

// ---- a little JSON, for Epic's manifests and catalog ------------------------
struct J {
    enum T { Null, Bool, Num, Str, Arr, Obj } t = Null;
    bool b = false;
    std::string s; // a string, or a number as written
    std::vector<J> a;
    std::vector<std::pair<std::string, J>> o;
    const J* get(const char* key) const {
        for (const auto& kv : o)
            if (kv.first == key) return &kv.second;
        return nullptr;
    }
    std::string str(const char* key) const {
        const J* v = get(key);
        return v && v->t == Str ? v->s : std::string();
    }
};

struct JParser {
    const char* p;
    const char* end;
    int depth = 0;
    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    }
    bool lit(const char* w) {
        const size_t n = strlen(w);
        if (static_cast<size_t>(end - p) < n || memcmp(p, w, n)) return false;
        p += n;
        return true;
    }
    bool str(std::string& out) {
        if (p >= end || *p != '"') return false;
        for (p++; p < end && *p != '"'; p++) {
            if (*p != '\\') {
                out += *p;
                continue;
            }
            if (++p >= end) return false;
            switch (*p) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'u': {
                if (end - p < 5) return false;
                unsigned cp = static_cast<unsigned>(strtoul(std::string(p + 1, p + 5).c_str(), nullptr, 16));
                p += 4;
                if (cp >= 0xD800 && cp < 0xDC00 && end - p >= 7 && p[1] == '\\' && p[2] == 'u') {
                    const unsigned lo = static_cast<unsigned>(strtoul(std::string(p + 3, p + 7).c_str(), nullptr, 16));
                    if (lo >= 0xDC00 && lo < 0xE000) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        p += 6;
                    }
                }
                if (cp < 0x80) out += static_cast<char>(cp);
                else if (cp < 0x800) out += static_cast<char>(0xC0 | cp >> 6), out += static_cast<char>(0x80 | (cp & 63));
                else if (cp < 0x10000)
                    out += static_cast<char>(0xE0 | cp >> 12), out += static_cast<char>(0x80 | ((cp >> 6) & 63)),
                        out += static_cast<char>(0x80 | (cp & 63));
                else
                    out += static_cast<char>(0xF0 | cp >> 18), out += static_cast<char>(0x80 | ((cp >> 12) & 63)),
                        out += static_cast<char>(0x80 | ((cp >> 6) & 63)), out += static_cast<char>(0x80 | (cp & 63));
                break;
            }
            default: out += *p;
            }
        }
        if (p >= end) return false;
        p++;
        return true;
    }
    bool value(J& v) {
        ws();
        if (p >= end || depth > 64) return false;
        if (*p == '{' || *p == '[') {
            const bool obj = *p == '{';
            v.t = obj ? J::Obj : J::Arr;
            p++;
            depth++;
            ws();
            if (p < end && *p == (obj ? '}' : ']')) {
                p++;
                depth--;
                return true;
            }
            for (;;) {
                if (obj) {
                    ws();
                    std::string key;
                    if (!str(key)) return false;
                    ws();
                    if (p >= end || *p++ != ':') return false;
                    v.o.emplace_back(std::move(key), J());
                    if (!value(v.o.back().second)) return false;
                } else {
                    v.a.emplace_back();
                    if (!value(v.a.back())) return false;
                }
                ws();
                if (p < end && *p == ',') {
                    p++;
                    continue;
                }
                if (p < end && *p == (obj ? '}' : ']')) {
                    p++;
                    depth--;
                    return true;
                }
                return false;
            }
        }
        if (*p == '"') {
            v.t = J::Str;
            return str(v.s);
        }
        if (lit("true")) return v.t = J::Bool, v.b = true, true;
        if (lit("false")) return v.t = J::Bool, true;
        if (lit("null")) return true;
        const char* from = p;
        while (p < end && (isdigit(static_cast<unsigned char>(*p)) || strchr("+-.eE", *p))) p++;
        if (p == from) return false;
        v.t = J::Num;
        v.s.assign(from, p);
        return true;
    }
};

bool ParseJson(const std::string& text, J& out) {
    size_t at = text.size() >= 3 && !memcmp(text.data(), "\xEF\xBB\xBF", 3) ? 3 : 0; // a BOM
    JParser jp{text.data() + at, text.data() + text.size()};
    return jp.value(out);
}

bool JTrue(const J* v) {
    return v && ((v->t == J::Bool && v->b) || (v->t == J::Str && (v->s == "true" || v->s == "True")));
}

std::string FromBase64(const std::string& text) {
    static const std::string digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    int table[256];
    for (int& t : table) t = -1;
    for (size_t i = 0; i < digits.size(); i++) table[static_cast<unsigned char>(digits[i])] = static_cast<int>(i);
    std::string out;
    out.reserve(text.size() / 4 * 3);
    unsigned acc = 0;
    int bits = 0;
    for (unsigned char c : text) {
        if (c == '=') break;
        const int d = table[c];
        if (d < 0) continue; // line ends and the like
        acc = (acc << 6) | static_cast<unsigned>(d);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((acc >> bits) & 255);
        }
    }
    return out;
}

std::wstring EpicData() {
    std::wstring base = Env(L"ProgramData");
    if (base.empty()) base = Env(L"PROGRAMDATA");
    return base.empty() ? std::wstring() : base + L"\\Epic\\EpicGamesLauncher\\Data";
}

// ---- pixels -------------------------------------------------------------------
// Premultiplied, as floats, for the reductions and the blending.
struct Pix {
    int w = 0, h = 0;
    std::vector<float> p; // r g b a
    float* at(int x, int y) { return &p[(static_cast<size_t>(y) * w + x) * 4]; }
    const float* at(int x, int y) const { return &p[(static_cast<size_t>(y) * w + x) * 4]; }
};

Pix FromRgba(int w, int h, const std::vector<uint8_t>& rgba) {
    Pix o;
    o.w = w;
    o.h = h;
    o.p.resize(static_cast<size_t>(w) * h * 4);
    for (size_t i = 0; i < o.p.size(); i += 4) {
        const float a = rgba[i + 3] / 255.0f;
        for (int k = 0; k < 3; k++) o.p[i + k] = rgba[i + k] / 255.0f * a;
        o.p[i + 3] = a;
    }
    return o;
}

Pix Crop(const Pix& s, int x0, int y0, int w, int h) {
    Pix o;
    o.w = w;
    o.h = h;
    o.p.resize(static_cast<size_t>(w) * h * 4);
    for (int y = 0; y < h; y++) memcpy(o.at(0, y), s.at(x0, y0 + y), sizeof(float) * 4 * w);
    return o;
}

// One direction of a resize: a tent filter as wide as the step between two
// samples, so that a reduction averages and an enlargement interpolates.
Pix ResizeAxis(const Pix& s, int n, bool across) {
    const int from = across ? s.w : s.h;
    Pix o;
    o.w = across ? n : s.w;
    o.h = across ? s.h : n;
    o.p.assign(static_cast<size_t>(o.w) * o.h * 4, 0.0f);
    const float scale = static_cast<float>(n) / from;
    const float r = (std::max)(1.0f, 1.0f / scale);
    const int lines = across ? s.h : s.w;
    for (int i = 0; i < n; i++) {
        const float c = (i + 0.5f) / scale - 0.5f;
        const int j0 = static_cast<int>(std::floor(c - r)) + 1, j1 = static_cast<int>(std::ceil(c + r)) - 1;
        std::vector<std::pair<int, float>> wts;
        float total = 0;
        for (int j = j0; j <= j1; j++) {
            const float wt = 1.0f - std::fabs(j - c) / r;
            if (wt <= 0) continue;
            wts.emplace_back((std::min)((std::max)(j, 0), from - 1), wt);
            total += wt;
        }
        if (total <= 0) continue;
        for (int l = 0; l < lines; l++) {
            float* d = across ? o.at(i, l) : o.at(l, i);
            for (const auto& jw : wts) {
                const float* sp = across ? s.at(jw.first, l) : s.at(l, jw.first);
                for (int k = 0; k < 4; k++) d[k] += sp[k] * jw.second / total;
            }
        }
    }
    return o;
}

Pix Resize(const Pix& s, int w, int h) {
    if (s.w == w && s.h == h) return s;
    return ResizeAxis(ResizeAxis(s, w, true), h, false);
}

void BoxBlur(Pix& s, int r, int passes) {
    std::vector<float> line;
    for (int pass = 0; pass < passes; pass++)
        for (int dir = 0; dir < 2; dir++) {
            const int n = dir ? s.h : s.w, lines = dir ? s.w : s.h;
            line.resize(static_cast<size_t>(n) * 4);
            for (int l = 0; l < lines; l++) {
                for (int i = 0; i < n; i++) memcpy(&line[static_cast<size_t>(i) * 4], dir ? s.at(l, i) : s.at(i, l), sizeof(float) * 4);
                for (int i = 0; i < n; i++) {
                    float acc[4] = {0, 0, 0, 0};
                    for (int j = i - r; j <= i + r; j++) {
                        const float* sp = &line[static_cast<size_t>((std::min)((std::max)(j, 0), n - 1)) * 4];
                        for (int k = 0; k < 4; k++) acc[k] += sp[k];
                    }
                    float* d = dir ? s.at(l, i) : s.at(i, l);
                    for (int k = 0; k < 4; k++) d[k] = acc[k] / (2 * r + 1);
                }
            }
        }
}

// The middle of the picture, as large a square as it holds.
Pix CenterSquare(const Pix& s) {
    const int side = (std::min)(s.w, s.h);
    return Crop(s, (s.w - side) / 2, (s.h - side) / 2, side, side);
}

// Over an opaque colour (premultiplied in, opaque out).
void Flatten(Pix& s, const float rgb[3]) {
    for (size_t i = 0; i < s.p.size(); i += 4) {
        const float rest = 1.0f - s.p[i + 3];
        for (int k = 0; k < 3; k++) s.p[i + k] += rgb[k] * rest;
        s.p[i + 3] = 1.0f;
    }
}

// `top` over `under` at (x, y).
void Over(Pix& under, const Pix& top, int x, int y, float opacity = 1.0f) {
    for (int ty = 0; ty < top.h; ty++) {
        const int uy = y + ty;
        if (uy < 0 || uy >= under.h) continue;
        for (int tx = 0; tx < top.w; tx++) {
            const int ux = x + tx;
            if (ux < 0 || ux >= under.w) continue;
            const float* t = top.at(tx, ty);
            float* u = under.at(ux, uy);
            const float rest = 1.0f - t[3] * opacity;
            for (int k = 0; k < 4; k++) u[k] = t[k] * opacity + u[k] * rest;
        }
    }
}

// The picture filling the square, blurred into colour and darkened: the ground
// the whole picture is shown on.
Pix BlurredGround(const Pix& s, int side, float dark) {
    Pix g = Resize(CenterSquare(s), 40, 40);
    const float base[3] = {0.12f, 0.13f, 0.14f};
    Flatten(g, base);
    BoxBlur(g, 3, 3);
    g = Resize(g, side, side);
    for (int y = 0; y < side; y++)
        for (int x = 0; x < side; x++) {
            // A little lighter at the top, as light on a box.
            const float v = dark * (1.08f - 0.22f * y / side);
            float* d = g.at(x, y);
            for (int k = 0; k < 3; k++) d[k] = (std::min)(1.0f, d[k] * v);
        }
    return g;
}

// A soft shadow of `top`'s shape, drawn at (x, y + drop) onto `under`.
void Shadow(Pix& under, const Pix& top, int x, int y, float strength) {
    const int side = under.w;
    Pix m;
    m.w = m.h = side;
    m.p.assign(static_cast<size_t>(side) * side * 4, 0.0f);
    const int drop = side / 48;
    for (int ty = 0; ty < top.h; ty++)
        for (int tx = 0; tx < top.w; tx++) {
            const int ux = x + tx, uy = y + ty + drop;
            if (ux >= 0 && uy >= 0 && ux < side && uy < side) m.at(ux, uy)[3] = top.at(tx, ty)[3];
        }
    Pix low = Resize(m, 64, 64);
    BoxBlur(low, 2, 3);
    m = Resize(low, side, side);
    for (int py = 0; py < side; py++)
        for (int px = 0; px < side; px++) {
            const float k = 1.0f - strength * (std::min)(1.0f, m.at(px, py)[3] * 1.3f);
            float* u = under.at(px, py);
            for (int c = 0; c < 3; c++) u[c] *= k;
        }
}

std::vector<uint8_t> ToRgba(const Pix& s) {
    std::vector<uint8_t> out(s.p.size());
    for (size_t i = 0; i < s.p.size(); i += 4) {
        const float a = s.p[i + 3];
        for (int k = 0; k < 3; k++) {
            const float v = a > 0 ? s.p[i + k] / a : 0;
            out[i + k] = static_cast<uint8_t>((std::min)(255.0f, (std::max)(0.0f, v * 255.0f + 0.5f)));
        }
        out[i + 3] = static_cast<uint8_t>((std::min)(255.0f, (std::max)(0.0f, a * 255.0f + 0.5f)));
    }
    return out;
}

// Contained in a box of bw x bh: the size it is drawn at.
void Fit(int w, int h, int bw, int bh, int& fw, int& fh) {
    const float k = (std::min)(static_cast<float>(bw) / w, static_cast<float>(bh) / h);
    fw = (std::max)(1, static_cast<int>(std::lround(w * k)));
    fh = (std::max)(1, static_cast<int>(std::lround(h * k)));
}

Pix ComposeCover(const Pix& s, int side) {
    int fw, fh;
    Fit(s.w, s.h, side, side, fw, fh);
    // Within a few pixels of square: it is the tile.
    if (fw >= side - side / 40 && fh >= side - side / 40) {
        Pix o = Resize(CenterSquare(s), side, side);
        const float base[3] = {0.12f, 0.13f, 0.14f};
        Flatten(o, base);
        return o;
    }
    Pix g = BlurredGround(s, side, 0.62f);
    Pix top = Resize(s, fw, fh);
    const int x = (side - fw) / 2, y = (side - fh) / 2;
    Shadow(g, top, x, y, 0.55f);
    Over(g, top, x, y);
    return g;
}

Pix ComposeIcon(const Pix& s, int side) {
    // The ground: the icon's own colour (what of it is not transparent, on
    // average), dark at the edges and lighter behind the icon.
    double sum[3] = {0, 0, 0}, alpha = 0;
    for (size_t i = 0; i < s.p.size(); i += 4) {
        for (int k = 0; k < 3; k++) sum[k] += s.p[i + k];
        alpha += s.p[i + 3];
    }
    float base[3] = {0.35f, 0.37f, 0.4f};
    if (alpha > 0)
        for (int k = 0; k < 3; k++) base[k] = static_cast<float>(sum[k] / alpha);
    Pix g;
    g.w = g.h = side;
    g.p.resize(static_cast<size_t>(side) * side * 4);
    for (int py = 0; py < side; py++)
        for (int px = 0; px < side; px++) {
            const float dx = (px + 0.5f) / side - 0.5f, dy = (py + 0.5f) / side - 0.45f;
            const float light = 0.22f + 0.3f * (std::max)(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 1.6f);
            float* d = g.at(px, py);
            for (int k = 0; k < 3; k++) d[k] = (std::min)(1.0f, base[k] * light + 0.04f);
            d[3] = 1.0f;
        }
    int fw, fh;
    const int box = side * 5 / 8;
    Fit(s.w, s.h, box, box, fw, fh);
    Pix top = Resize(s, fw, fh);
    const int x = (side - fw) / 2, y = (side - fh) / 2;
    Shadow(g, top, x, y, 0.5f);
    Over(g, top, x, y);
    return g;
}

// A picture with no title on it (Steam's hero) filling the square, the logo
// over its lower part on a darkening that keeps it readable.
Pix ComposeWithLogo(const Pix& s, const Pix& logo, int side) {
    Pix o = Resize(CenterSquare(s), side, side);
    const float base[3] = {0.12f, 0.13f, 0.14f};
    Flatten(o, base);
    for (int y = side / 2; y < side; y++) {
        const float t = static_cast<float>(y - side / 2) / (side / 2);
        for (int x = 0; x < side; x++) {
            float* d = o.at(x, y);
            for (int k = 0; k < 3; k++) d[k] *= 1.0f - 0.55f * t * t;
        }
    }
    int fw, fh;
    Fit(logo.w, logo.h, side * 4 / 5, side * 7 / 20, fw, fh);
    Pix top = Resize(logo, fw, fh);
    const int x = (side - fw) / 2, y = side * 3 / 4 - fh / 2;
    Shadow(o, top, x, y, 0.35f);
    Over(o, top, x, y);
    return o;
}

// ---- fetching -------------------------------------------------------------------

bool StartsWith(const std::string& s, const char* p) {
    return s.compare(0, strlen(p), p) == 0;
}

// A file:// address as a path of this system ("file:///C:/a%20b/c.jpg" -> C:\a b\c.jpg).
std::wstring FilePath(const std::string& url) {
    std::string p = url.substr(7);
    std::string plain;
    for (size_t i = 0; i < p.size(); i++) {
        if (p[i] == '%' && i + 2 < p.size() && isxdigit(static_cast<unsigned char>(p[i + 1])) &&
            isxdigit(static_cast<unsigned char>(p[i + 2]))) {
            plain += static_cast<char>(strtoul(p.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            plain += p[i];
        }
    }
#ifdef _WIN32
    if (plain.size() >= 3 && plain[0] == '/' && plain[2] == ':') plain.erase(0, 1);
    return Slashed(Widen(plain));
#else
    return Widen(plain);
#endif
}

void SplitUrl(const std::string& url, std::string& host, std::string& path) {
    const size_t from = url.find("://") + 3;
    const size_t slash = url.find('/', from);
    host = url.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
    path = slash == std::string::npos ? "/" : url.substr(slash);
}

bool ImageBytes(const std::string& b) {
    return (b.size() > 8 && !memcmp(b.data(), "\x89PNG", 4)) || (b.size() > 3 && !memcmp(b.data(), "\xFF\xD8\xFF", 3)) ||
           (b.size() > 12 && !memcmp(b.data(), "RIFF", 4) && !memcmp(b.data() + 8, "WEBP", 4));
}

// The first of the files Steam keeps that is here, of those named.
std::wstring FirstCached(const SteamApp& app, std::initializer_list<const char*> names) {
    for (const char* n : names) {
        const std::wstring f = SteamCached(app, n);
        if (!f.empty()) return f;
    }
    return {};
}

} // namespace

bool SteamAppOf(const std::wstring& exe, SteamApp& out) {
    out = SteamApp();
    const std::wstring path = Slashed(exe), low = LowerW(path);
    const size_t at = low.find(L"\\steamapps\\common\\");
    if (at == std::wstring::npos) return false;
    const size_t from = at + 18, end = low.find(L'\\', from);
    if (end == std::wstring::npos || end == from) return false;
    const std::wstring dir = low.substr(from, end - from);
    out.library = path.substr(0, at);
    const std::wstring apps = out.library + L"\\steamapps";
    std::map<std::string, std::string> found;
    for (const pchost::Entry& e : List(apps)) {
        const std::wstring n = LowerW(e.name);
        if (e.dir || n.rfind(L"appmanifest_", 0) != 0 || n.size() < 17 || n.compare(n.size() - 4, 4, L".acf")) continue;
        std::string text;
        if (!Read(apps + L"\\" + e.name, text, 1u << 20)) continue;
        std::map<std::string, std::string> v = AcfValues(text);
        if (LowerW(Widen(v["installdir"])) != dir || v["appid"].empty()) continue;
        found = std::move(v);
        break;
    }
    if (found.empty()) return false;
    out.appid = found["appid"];
    for (char c : out.appid)
        if (!isdigit(static_cast<unsigned char>(c))) return false;
    out.name = Widen(found["name"]);
    // Steam itself: where it said it was, the library when it is Steam's own
    // folder, what it recorded in the registry, the usual places.
    std::vector<std::wstring> places;
    if (!found["launcherpath"].empty()) places.push_back(Parent(Slashed(Widen(found["launcherpath"]))));
    places.push_back(out.library);
#ifdef _WIN32
    wchar_t reg[MAX_PATH];
    DWORD size = sizeof reg;
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", RRF_RT_REG_SZ, nullptr, reg, &size) ==
        ERROR_SUCCESS)
        places.push_back(Slashed(reg));
#else
    const std::wstring home = Env(L"HOME");
    if (!home.empty())
        for (const wchar_t* p : {L"/.steam/steam", L"/.local/share/Steam", L"/.var/app/com.valvesoftware.Steam/.local/share/Steam"})
            places.push_back(home + p);
#endif
    for (const std::wstring& p : places)
        if (HasLibraryCache(p)) {
            out.steam = p;
            break;
        }
    return true;
}

std::wstring SteamCached(const SteamApp& app, const std::string& file) {
    if (app.steam.empty() || app.appid.empty()) return {};
    const std::wstring cache = app.steam + L"\\appcache\\librarycache", name = Widen(file);
    const std::wstring own = cache + L"\\" + Widen(app.appid);
    if (Exists(own + L"\\" + name)) return own + L"\\" + name;
    for (const pchost::Entry& e : List(own)) // (newer Steams keep some under a hash)
        if (e.dir && Exists(own + L"\\" + e.name + L"\\" + name)) return own + L"\\" + e.name + L"\\" + name;
    if (Exists(cache + L"\\" + Widen(app.appid) + L"_" + name)) return cache + L"\\" + Widen(app.appid) + L"_" + name;
    return {};
}

std::string SteamImageUrl(const std::string& appid, const std::string& file) {
    const std::string base = Narrow(Env(L"NSWHOME_STEAMCDN"));
    if (!base.empty()) return base + (base.back() == '/' ? "" : "/") + appid + "/" + file;
    return "https://cdn.cloudflare.steamstatic.com/steam/apps/" + appid + "/" + file;
}

bool EpicAppOf(const std::wstring& exe, EpicApp& out) {
    out = EpicApp();
    const std::wstring data = EpicData();
    if (data.empty() || exe.empty()) return false;
    const std::wstring low = LowerW(Slashed(exe));
    const std::wstring dir = data + L"\\Manifests";
    size_t best = 0;
    for (const pchost::Entry& e : List(dir)) {
        const std::wstring n = LowerW(e.name);
        if (e.dir || n.size() < 6 || n.compare(n.size() - 5, 5, L".item")) continue;
        std::string text;
        J m;
        if (!Read(dir + L"\\" + e.name, text, 4u << 20) || !ParseJson(text, m) || m.t != J::Obj) continue;
        std::wstring where = LowerW(Slashed(Widen(m.str("InstallLocation"))));
        while (!where.empty() && where.back() == L'\\') where.pop_back();
        // Inside its folder (the longest such, for a game installed inside another's).
        if (where.empty() || low.size() <= where.size() || low.compare(0, where.size(), where) || low[where.size()] != L'\\' ||
            where.size() <= best)
            continue;
        best = where.size();
        out.ns = m.str("CatalogNamespace");
        out.catalogItemId = m.str("CatalogItemId");
        out.appName = m.str("AppName");
        out.name = Widen(m.str("DisplayName"));
        out.installDir = Slashed(Widen(m.str("InstallLocation")));
        out.requiresAuth = JTrue(m.get("bRequiresAuth"));
    }
    return best > 0 && !out.appName.empty();
}

std::wstring EpicLaunchUrl(const EpicApp& app) {
    // ':' within the one path part, as the launcher's own shortcuts write it.
    return L"com.epicgames.launcher://apps/" + Widen(app.ns) + L"%3A" + Widen(app.catalogItemId) + L"%3A" + Widen(app.appName) +
           L"?action=launch&silent=true";
}

std::vector<std::string> EpicImageUrls(const EpicApp& app) {
    std::vector<std::string> out;
    std::string text;
    if (app.catalogItemId.empty() || !Read(EpicData() + L"\\Catalog\\catcache.bin", text)) return out;
    // A file of base64 standing for a JSON list of catalog items; the plain
    // list is read as well.
    J all;
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return out;
    if (!ParseJson(text[first] == '[' ? text : FromBase64(text), all) || all.t != J::Arr) return out;
    for (const J& item : all.a) {
        if (item.t != J::Obj || item.str("id") != app.catalogItemId) continue;
        if (!app.ns.empty() && !item.str("namespace").empty() && item.str("namespace") != app.ns) continue;
        const J* images = item.get("keyImages");
        if (!images || images->t != J::Arr) continue;
        for (const char* want : {"DieselGameBoxTall", "DieselGameBox", "Thumbnail", "OfferImageTall", "OfferImageWide"})
            for (const J& im : images->a)
                if (im.t == J::Obj && im.str("type") == want && !im.str("url").empty() &&
                    std::find(out.begin(), out.end(), im.str("url")) == out.end())
                    out.push_back(im.str("url"));
        break;
    }
    return out;
}

namespace {
std::string GridApi(const std::string& path, const std::string& apiKey, std::string& body) {
    if (apiKey.empty()) return "NO_API_KEY";
    return update::GetPublic("www.steamgriddb.com", "/api/v2" + path, body, 4u << 20, apiKey);
}

std::string JsonId(const J* value) {
    if (!value) return {};
    if (value->t == J::Str || value->t == J::Num) return value->s;
    return {};
}

std::string UrlEncode(const std::string& text) {
    static const char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
            out += static_cast<char>(c);
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
} // namespace

std::string SteamGridGames(const std::wstring& name, const std::string& apiKey, std::vector<SteamGridGame>& out) {
    out.clear();
    if (name.empty()) return "NO_NAME";
    std::string body;
    std::string err = GridApi("/search/autocomplete/" + UrlEncode(Narrow(name)), apiKey, body);
    if (!err.empty()) return err;
    J root;
    if (!ParseJson(body, root) || root.t != J::Obj || !JTrue(root.get("success"))) return "BAD_RESPONSE";
    const J* data = root.get("data");
    if (!data || data->t != J::Arr) return "BAD_RESPONSE";
    for (const J& item : data->a) {
        if (item.t != J::Obj) continue;
        const std::string id = JsonId(item.get("id"));
        const std::string title = item.str("name");
        if (id.empty() || title.empty()) continue;
        out.push_back({id, Widen(title)});
    }
    return {};
}

std::string SteamGridImages(const std::string& gameId, const std::string& apiKey, int resolution,
                            std::vector<SteamGridImage>& out) {
    out.clear();
    if (gameId.empty() || gameId.size() > 20 ||
        !std::all_of(gameId.begin(), gameId.end(), [](unsigned char c) { return isdigit(c); }))
        return "BAD_ID";
    if (resolution != 512 && resolution != 1024) return "BAD_RESOLUTION";
    std::string body;
    std::string err = GridApi("/grids/game/" + gameId + "?dimensions=" + std::to_string(resolution) + "x" +
                                  std::to_string(resolution),
                              apiKey, body);
    if (!err.empty()) return err;
    J root;
    if (!ParseJson(body, root) || root.t != J::Obj || !JTrue(root.get("success"))) return "BAD_RESPONSE";
    const J* data = root.get("data");
    if (!data || data->t != J::Arr) return "BAD_RESPONSE";
    for (const J& item : data->a) {
        if (item.t != J::Obj) continue;
        const std::string url = item.str("url");
        const std::string thumb = item.str("thumb");
        const std::string id = JsonId(item.get("id"));
        const J* width = item.get("width");
        const J* height = item.get("height");
        if (url.empty() || !width || !height || (width->t != J::Num && width->t != J::Str) ||
            (height->t != J::Num && height->t != J::Str) || !AllowedUrl(url))
            continue;
        const int w = atoi(width->s.c_str()), h = atoi(height->s.c_str());
        if (w != h || w != resolution) continue;
        out.push_back({url, AllowedUrl(thumb) ? thumb : std::string(), id, w, h});
    }
    return {};
}

bool AllowedUrl(const std::string& url) {
    if (StartsWith(url, "file://")) return true;
    if (!StartsWith(url, "https://")) return false;
    std::string host, path;
    SplitUrl(url, host, path);
    for (char& c : host) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    static const char* const hosts[] = {"cdn.cloudflare.steamstatic.com", "cdn.akamai.steamstatic.com",
                                        "shared.cloudflare.steamstatic.com", "shared.akamai.steamstatic.com",
                                        "steamcdn-a.akamaihd.net", "cdn1.epicgames.com", "cdn2.epicgames.com",
                                        "cdn1.unrealengine.com", "cdn2.unrealengine.com", "cdn.steamgriddb.com",
                                        "cdn2.steamgriddb.com"};
    for (const char* h : hosts)
        if (host == h) {
            // Plain characters only: the address goes into a request (and, off
            // Windows, onto a command line).
            for (char c : path)
                if (!(isalnum(static_cast<unsigned char>(c)) || strchr("/._-~%?=&+:,", c))) return false;
            return true;
        }
    return false;
}

std::string Fetch(const std::string& url, const std::wstring& outFile) {
    if (!AllowedUrl(url)) return "REFUSED";
    std::string body;
    if (StartsWith(url, "file://")) {
        if (!Read(FilePath(url), body, 32u << 20)) return "MISSING";
    } else {
        // An offscreen run (the tests) asks nothing of the network.
        if (pchost::Offscreen()) return "OFFLINE";
        std::string host, path;
        SplitUrl(url, host, path);
        const std::string err = update::GetPublic(host, path, body, 32u << 20);
        if (err == "NOT_FOUND") return "MISSING";
        if (!err.empty()) return "OFFLINE";
    }
    if (!ImageBytes(body)) return "MISSING";
    return pchost::WriteText(outFile, body) ? "" : "IO";
}

bool ComposeTilePixels(int w, int h, const std::vector<uint8_t>& rgba, Kind kind, int side, std::vector<uint8_t>& out) {
    out.clear();
    if (w < 1 || h < 1 || side < 16 || side > 2048 || rgba.size() != static_cast<size_t>(w) * h * 4) return false;
    const Pix s = FromRgba(w, h, rgba);
    out = ToRgba(kind == Kind::Icon ? ComposeIcon(s, side) : ComposeCover(s, side));
    return true;
}

bool ComposeTile(const std::wstring& image, Kind kind, int side, const std::wstring& outPng, const std::wstring& logo) {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba, out;
    if (!gfx::LoadPixels(image, 2048, w, h, rgba)) return false;
    if (!logo.empty()) {
        int lw = 0, lh = 0;
        std::vector<uint8_t> lp;
        if (!gfx::LoadPixels(logo, 1024, lw, lh, lp)) return false;
        out = ToRgba(ComposeWithLogo(FromRgba(w, h, rgba), FromRgba(lw, lh, lp), side));
    } else if (!ComposeTilePixels(w, h, rgba, kind, side, out)) {
        return false;
    }
    return gfx::SavePixelsPng(outPng, side, side, out);
}

#ifdef _WIN32
namespace {
BOOL CALLBACK FirstGroup(HMODULE, LPCWSTR, LPWSTR name, LONG_PTR lp) {
    auto* out = reinterpret_cast<std::pair<bool, std::wstring>*>(lp);
    // (A number is carried as "#<number>", which FindResource reads back.)
    out->second = IS_INTRESOURCE(name) ? L"#" + std::to_wstring(reinterpret_cast<ULONG_PTR>(name)) : std::wstring(name);
    out->first = true;
    return FALSE;
}

// The icon drawn on a ground of one colour, as 32-bit pixels.
bool PaintIcon(HICON icon, int side, DWORD ground, std::vector<DWORD>& px) {
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = side;
    bi.bmiHeader.biHeight = -side;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    DWORD* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), nullptr, 0) : nullptr;
    bool ok = dc && dib && bits;
    if (ok) {
        HGDIOBJ old = SelectObject(dc, dib);
        for (int i = 0; i < side * side; i++) bits[i] = ground;
        ok = DrawIconEx(dc, 0, 0, icon, side, side, 0, nullptr, DI_NORMAL) != 0;
        GdiFlush();
        px.assign(bits, bits + static_cast<size_t>(side) * side);
        SelectObject(dc, old);
    }
    if (dib) DeleteObject(dib);
    if (dc) DeleteDC(dc);
    return ok;
}
} // namespace

bool ExeIcon(const std::wstring& exe, int& side, std::vector<uint8_t>& rgba) {
    side = 0;
    rgba.clear();
    // The program's own icon at the largest size it carries, read from the
    // file as data (nothing of the program runs).
    HICON icon = nullptr;
    if (HMODULE mod = LoadLibraryExW(exe.c_str(), nullptr, LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) {
        std::pair<bool, std::wstring> group;
        EnumResourceNamesW(mod, RT_GROUP_ICON, FirstGroup, reinterpret_cast<LONG_PTR>(&group));
        HRSRC dir = group.first ? FindResourceW(mod, group.second.c_str(), RT_GROUP_ICON) : nullptr;
        const BYTE* d = dir ? static_cast<const BYTE*>(LockResource(LoadResource(mod, dir))) : nullptr;
        const DWORD dirSize = dir ? SizeofResource(mod, dir) : 0;
        // An icon group: a 6-byte header (the count in its last two bytes),
        // then 14 bytes per picture: width and height (0 means 256), colours,
        // a spare byte, planes, bits per pixel, the size, and the picture's id.
        int best = -1, bestBits = 0;
        const int count = d && dirSize >= 6 ? d[4] | d[5] << 8 : 0;
        for (int i = 0; i < count && 6 + (i + 1) * 14 <= static_cast<int>(dirSize); i++) {
            const BYTE* e = d + 6 + i * 14;
            const int w = e[0] ? e[0] : 256, bits = e[6] | e[7] << 8;
            if (w > side || (w == side && bits > bestBits)) {
                side = w;
                bestBits = bits;
                best = e[12] | e[13] << 8;
            }
        }
        HRSRC res = best >= 0 ? FindResourceW(mod, MAKEINTRESOURCEW(best), RT_ICON) : nullptr;
        if (res)
            icon = CreateIconFromResourceEx(static_cast<PBYTE>(LockResource(LoadResource(mod, res))), SizeofResource(mod, res),
                                            TRUE, 0x00030000, side, side, LR_DEFAULTCOLOR);
        FreeLibrary(mod);
    }
    if (!icon) {
        side = 0;
        return false;
    }
    // Drawn on black and on white: what differs between the two is how much of
    // the ground shows through, which gives the transparency back whatever kind
    // of icon it is (GDI keeps no alpha of its own).
    std::vector<DWORD> black, white;
    const bool ok = PaintIcon(icon, side, 0x00000000, black) && PaintIcon(icon, side, 0x00FFFFFF, white);
    DestroyIcon(icon);
    if (!ok) {
        side = 0;
        return false;
    }
    rgba.resize(static_cast<size_t>(side) * side * 4);
    bool any = false;
    for (size_t i = 0; i < black.size(); i++) {
        int a = 0;
        uint8_t* to = &rgba[i * 4];
        for (int k = 0; k < 3; k++) {
            const int b = (black[i] >> (16 - 8 * k)) & 255, w = (white[i] >> (16 - 8 * k)) & 255;
            a = (std::max)(a, 255 - (w - b));
        }
        a = (std::min)(255, (std::max)(0, a));
        for (int k = 0; k < 3; k++) {
            const int b = (black[i] >> (16 - 8 * k)) & 255;
            to[k] = static_cast<uint8_t>(a ? (std::min)(255, (b * 255 + a / 2) / a) : 0);
        }
        to[3] = static_cast<uint8_t>(a);
        any = any || a > 0;
    }
    if (!any) {
        side = 0;
        rgba.clear();
    }
    return any;
}
#else
bool ExeIcon(const std::wstring&, int& side, std::vector<uint8_t>& rgba) {
    side = 0;
    rgba.clear();
    return false;
}
#endif

bool MakeProgramTile(const std::wstring& exe, const std::wstring& outPng, const std::wstring& scratch, std::string& how) {
    how.clear();
    bool offline = false;
    pchost::MakeDir(scratch);
    const std::wstring tmp = scratch + L"\\" + outPng.substr(outPng.find_last_of(L"\\/") + 1) + L".img"; // one per picture
    // Fetched and composed, the download gone after.
    auto fromUrl = [&](const std::string& url) {
        const std::string err = Fetch(url, tmp);
        if (err == "OFFLINE") offline = true;
        const bool ok = err.empty() && ComposeTile(tmp, Kind::Cover, kTileSide, outPng);
        pchost::Remove(tmp);
        return ok;
    };

    SteamApp steam;
    if (SteamAppOf(exe, steam)) {
        const std::wstring capsule = FirstCached(steam, {"library_600x900.jpg", "library_600x900_2x.jpg"});
        const std::wstring header = SteamCached(steam, "header.jpg");
        const std::wstring hero = SteamCached(steam, "library_hero.jpg"), logo = SteamCached(steam, "logo.png");
        how = "steam:" + steam.appid;
        if (!capsule.empty() && ComposeTile(capsule, Kind::Cover, kTileSide, outPng)) return true;
        if (!hero.empty() && !logo.empty() && ComposeTile(hero, Kind::Cover, kTileSide, outPng, logo)) return true;
        for (const char* f : {"library_600x900.jpg", "header.jpg"})
            if (fromUrl(SteamImageUrl(steam.appid, f))) return true;
        if (Env(L"NSWHOME_STEAMCDN").empty() &&
            fromUrl("https://shared.cloudflare.steamstatic.com/store_item_assets/steam/apps/" + steam.appid +
                    "/library_600x900.jpg"))
            return true;
        if (!header.empty() && ComposeTile(header, Kind::Cover, kTileSide, outPng)) return true;
    }
    EpicApp epic;
    if (EpicAppOf(exe, epic)) {
        how = "epic:" + epic.catalogItemId;
        for (const std::string& url : EpicImageUrls(epic))
            if (fromUrl(url)) return true;
    }
    int side = 0;
    std::vector<uint8_t> rgba, out;
    if (ExeIcon(exe, side, rgba) && ComposeTilePixels(side, side, rgba, Kind::Icon, kTileSide, out) &&
        gfx::SavePixelsPng(outPng, kTileSide, kTileSide, out)) {
        how = offline ? "icon-retry" : "icon";
        return true;
    }
    how = offline ? "retry" : "";
    return false;
}

} // namespace art
