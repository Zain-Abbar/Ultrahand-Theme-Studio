// Ultrahand Theme Studio for Nintendo Switch
// Made by Claude Pro and Zain Abbar. Fan-made, not affiliated with the Ultrahand developers.
//
// Builds as a Switch homebrew .nro (devkitA64 + libnx + switch-sdl2) and, for testing,
// as a desktop program (plain SDL2). Desktop builds use ./sdmc/ as the SD card.

#include <SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <functional>
#include <algorithm>
#include <dirent.h>
#include <sys/stat.h>

#ifdef __SWITCH__
#include <switch.h>
#define SD_ROOT "sdmc:/"
#else
#define SD_ROOT "./sdmc/"
#endif

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include "theme_keys.hpp"

static const char* APP_VERSION_STR = "1.0.0";
static const int W = 1280, H = 720, PW = 448; // screen, preview (overlay) width

static const std::string UH_DIR = std::string(SD_ROOT) + "config/ultrahand/";
static const std::string THEMES_DIR = UH_DIR + "themes/";
static const std::string ACTIVE_THEME = UH_DIR + "theme.ini";
static const std::string STUDIO_DIR = std::string(SD_ROOT) + "config/ultrahand-theme-studio/";
static const std::string DRAFT_FILE = STUDIO_DIR + "draft.ini";

// ---------------------------------------------------------------- small helpers
struct Col { Uint8 r, g, b, a; };
static Col rgba(Uint32 hex, Uint8 a = 255) { return { (Uint8)(hex >> 16), (Uint8)(hex >> 8), (Uint8)hex, a }; }
static Col withA(Col c, int a) { c.a = (Uint8)std::max(0, std::min(255, a)); return c; }
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }

static bool parseHex6(const std::string& s0, Uint32& out) {
    std::string s = s0;
    while (!s.empty() && (s[0] == '#' || s[0] == ' ')) s.erase(0, 1);
    if (s.size() >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s.erase(0, 2);
    if (s.size() == 3) s = std::string() + s[0] + s[0] + s[1] + s[1] + s[2] + s[2];
    if (s.size() < 6) return false;
    Uint32 v = 0;
    for (int i = 0; i < 6; i++) {
        char c = s[i]; int d;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
        else return false;
        v = v * 16 + d;
    }
    out = v; return true;
}
static std::string hex6(Uint32 v) { char b[8]; snprintf(b, sizeof b, "%06X", (unsigned)(v & 0xFFFFFF)); return b; }
static int parseInt(const std::string& s, int def) {
    if (s.empty()) return def;
    int v = 0, i = 0; bool any = false;
    while (i < (int)s.size() && s[i] == ' ') i++;
    for (; i < (int)s.size() && s[i] >= '0' && s[i] <= '9'; i++) { v = v * 10 + (s[i] - '0'); any = true; }
    return any ? v : def;
}
static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::string lower(std::string s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }

static void rgb2hsl(Uint32 c, float& h, float& s, float& l) {
    float r = ((c >> 16) & 255) / 255.f, g = ((c >> 8) & 255) / 255.f, b = (c & 255) / 255.f;
    float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    l = (mx + mn) / 2; h = 0; s = 0;
    if (mx != mn) {
        float d = mx - mn;
        s = l > .5f ? d / (2 - mx - mn) : d / (mx + mn);
        if (mx == r) h = (g - b) / d + (g < b ? 6 : 0);
        else if (mx == g) h = (b - r) / d + 2;
        else h = (r - g) / d + 4;
        h *= 60;
    }
    s *= 100; l *= 100;
}
static Uint32 hsl2rgb(float h, float s, float l) {
    h = fmodf(fmodf(h, 360.f) + 360.f, 360.f); s = clampf(s, 0, 100) / 100; l = clampf(l, 0, 100) / 100;
    auto k = [&](float n) { return fmodf(n + h / 30, 12); };
    float a = s * std::min(l, 1 - l);
    auto f = [&](float n) { return l - a * std::max(-1.f, std::min(k(n) - 3, std::min(9 - k(n), 1.f))); };
    int r = (int)lroundf(f(0) * 255), g = (int)lroundf(f(8) * 255), b = (int)lroundf(f(4) * 255);
    return (Uint32)(clampi(r, 0, 255) << 16 | clampi(g, 0, 255) << 8 | clampi(b, 0, 255));
}
static Uint32 mix(Uint32 a, Uint32 b, float t) {
    int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
    int g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
    int bl = (int)((a & 255) * (1 - t) + (b & 255) * t);
    return (Uint32)(r << 16 | g << 8 | bl);
}
static float lum(Uint32 c) {
    auto ch = [](int v) { float x = v / 255.f; return x <= .03928f ? x / 12.92f : powf((x + .055f) / 1.055f, 2.4f); };
    return .2126f * ch((c >> 16) & 255) + .7152f * ch((c >> 8) & 255) + .0722f * ch(c & 255);
}

static bool fileExists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
static void mkdirs(const std::string& path) {
    std::string cur;
    for (size_t i = 0; i < path.size(); i++) {
        cur += path[i];
        if (path[i] == '/' && cur.size() > 2 && cur.compare(cur.size() - 2, 2, ":/") != 0) mkdir(cur.c_str(), 0777);
    }
}
static bool readFile(const std::string& p, std::string& out) {
    FILE* f = fopen(p.c_str(), "rb"); if (!f) return false;
    char buf[4096]; size_t n; out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f); return true;
}
static bool writeFile(const std::string& p, const std::string& data) {
    FILE* f = fopen(p.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
    fclose(f); return ok;
}

// ---------------------------------------------------------------- theme model
static const std::map<std::string, std::string> PAIR = {
    {"bg_color", "bg_alpha"}, {"click_color", "click_alpha"}, {"progress_color", "progress_alpha"},
    {"selection_bg_color", "selection_bg_alpha"}, {"separator_color", "separator_alpha"},
    {"table_bg_color", "table_bg_alpha"}, {"widget_backdrop_color", "widget_backdrop_alpha"}};

enum KType { KT_COLOR, KT_ALPHA, KT_BOOL };
static KType ktype(const std::string& k) {
    if (k.size() > 6 && k.compare(k.size() - 6, 6, "_alpha") == 0) return KT_ALPHA;
    if (k == "invert_bg_click_color") return KT_BOOL;
    return KT_COLOR;
}

struct Theme {
    std::string name = "my_theme";
    std::map<std::string, std::string> v;            // every known key
    std::vector<std::pair<std::string, std::string>> extra; // unknown keys, kept as-is
    Uint32 col(const std::string& k) const {
        Uint32 c = 0; auto it = v.find(k);
        if (it != v.end() && parseHex6(it->second, c)) return c;
        return 0xFF00FF;
    }
    int alpha(const std::string& k) const { auto it = v.find(k); return it == v.end() ? 15 : clampi(parseInt(it->second, 15), 0, 15); }
    bool flag(const std::string& k) const { auto it = v.find(k); return it != v.end() && lower(it->second) == "true"; }
    Col c(const std::string& k, int a255 = 255) const { return rgba(col(k), (Uint8)a255); }
    Col ca(const std::string& k) const { auto p = PAIR.find(k); int a = p == PAIR.end() ? 15 : alpha(p->second); return rgba(col(k), (Uint8)(a * 17)); }
    bool operator==(const Theme& o) const { return name == o.name && v == o.v && extra == o.extra; }
};

static Theme defaultTheme() {
    Theme t;
    for (int i = 0; i < NKEYS; i++) t.v[KEYS[i].key] = KEYS[i].def;
    for (int i = 0; i < NALPHAS; i++) t.v[ALPHAS[i].key] = ALPHAS[i].def;
    return t;
}

static bool parseTheme(const std::string& text, Theme& t, int* hits = nullptr) {
    Theme r = defaultTheme(); r.name = t.name;
    std::string sec; int n = 0; size_t pos = 0;
    while (pos < text.size()) {
        size_t e = text.find('\n', pos); if (e == std::string::npos) e = text.size();
        std::string line = trim(text.substr(pos, e - pos)); pos = e + 1;
        if (line.empty()) continue;
        if (line[0] == ';' || line[0] == '#') {
            if (line.compare(0, 7, "; name=") == 0) { std::string nm = trim(line.substr(7)); if (!nm.empty()) r.name = nm; }
            continue;
        }
        if (line[0] == '[') { size_t c = line.find(']'); sec = lower(trim(line.substr(1, c == std::string::npos ? std::string::npos : c - 1))); continue; }
        size_t eq = line.find('='); if (eq == std::string::npos) continue;
        if (!sec.empty() && sec != "theme") continue;
        std::string k = trim(line.substr(0, eq)), val = trim(line.substr(eq + 1));
        if (r.v.count(k)) {
            KType kt = ktype(k);
            if (kt == KT_COLOR) { Uint32 c; if (parseHex6(val, c)) { r.v[k] = hex6(c); n++; } }
            else if (kt == KT_ALPHA) { r.v[k] = std::to_string(clampi(parseInt(val, 15), 0, 15)); n++; }
            else { r.v[k] = lower(val) == "true" ? "true" : "false"; n++; }
        } else if (k == "trackbar_color") { Uint32 c; if (parseHex6(val, c)) { r.v["scrollbar_color"] = hex6(c); n++; } }
        else r.extra.push_back({k, val});
    }
    if (hits) *hits = n;
    if (n == 0) return false;
    t = r; return true;
}

static std::string serialize(const Theme& t) {
    std::string o = "; name=" + t.name + "\n; Made with Ultrahand Theme Studio (Switch)\n[theme]\n";
    std::vector<std::string> ks; for (auto& kv : t.v) ks.push_back(kv.first);
    std::sort(ks.begin(), ks.end());
    for (auto& k : ks) o += k + "=" + t.v.at(k) + "\n";
    for (auto& e : t.extra) o += e.first + "=" + e.second + "\n";
    return o;
}

// ---------------------------------------------------------------- presets
struct Pal { const char* name; const char* desc; Uint32 bg; int bgA; Uint32 text, sub, acc1, acc2, selBg; int selA; Uint32 selText, sep, on, off, warn, err, click, panel; };
static const Pal PALS[] = {
    {"Midnight Neon", "Violet night, hot pink and cyan.", 0x05010F, 14, 0xEDE7FF, 0x7D6BB3, 0xFF3CAC, 0x00F5D4, 0x1A0B3D, 12, 0xFFFFFF, 0x3A1F6E, 0x00F5D4, 0x6C5A9A, 0xFEE440, 0xFF2E63, 0x7B2FF7, 0x140832},
    {"Pure OLED", "Deep blacks, minimal distractions.", 0x000000, 15, 0xE8E8E8, 0x6A6A6A, 0xFFFFFF, 0x6E6E6E, 0x111111, 15, 0xFFFFFF, 0x1E1E1E, 0xFFFFFF, 0x5A5A5A, 0xE0E0E0, 0xFF5555, 0x9A9A9A, 0x0C0C0C},
    {"Sakura", "Soft pinks on dark plum.", 0x2A1720, 13, 0xFFEFF5, 0xB88AA0, 0xFF8FB8, 0xFFE3EC, 0x4A2536, 12, 0xFFFFFF, 0x6B3F55, 0xFFB7D0, 0x9A7083, 0xFFD6A5, 0xFF5A7A, 0xFF8FB8, 0x3A1F2C},
    {"Arctic", "Cool blues and crisp highlights.", 0x07141F, 13, 0xEAF6FF, 0x6E93AD, 0x7FD4FF, 0xFFFFFF, 0x103249, 12, 0xFFFFFF, 0x1F4057, 0x9BF0FF, 0x5D7C92, 0xFFE27A, 0xFF6B7A, 0x3FA9F5, 0x0D2232},
    {"Ember", "Warm oranges and earthy tones.", 0x1A0F08, 13, 0xFFEEDD, 0xA07A5C, 0xFF7A1A, 0xFFD166, 0x3A1E0C, 12, 0xFFFFFF, 0x4D2C16, 0xFFC46B, 0x86695A, 0xFFD166, 0xFF4D3D, 0xE85D04, 0x2A170B},
    {"Sunset", "Coral, gold and dusk red.", 0x1E0E12, 13, 0xFFF1E6, 0xB07A6A, 0xFF7B54, 0xFFD166, 0x3A1A1E, 12, 0xFFFFFF, 0x5C2A2A, 0xFFD166, 0x906458, 0xFFB25B, 0xFF5E62, 0xFF5E62, 0x2E1418},
    {"Pocket Green", "Four-shade handheld retro.", 0x0F380F, 15, 0x9BBC0F, 0x6E9A2E, 0x9BBC0F, 0x306230, 0x8BAC0F, 15, 0x0F380F, 0x306230, 0xC4E04A, 0x5E8A30, 0xC4E04A, 0xE0F070, 0x9BBC0F, 0x306230},
};
static const int NPALS = sizeof(PALS) / sizeof(PALS[0]);

static Theme themeFromPal(const Pal& p) {
    Theme t = defaultTheme();
    auto S = [&](const char* k, Uint32 c) { t.v[k] = hex6(c); };
    auto A = [&](const char* k, int a) { t.v[k] = std::to_string(a); };
    Uint32 knob = mix(p.text, p.bg, .35f);
    S("bg_color", p.bg); A("bg_alpha", p.bgA);
    S("widget_backdrop_color", p.bg); A("widget_backdrop_alpha", 12); S("widget_border_color", p.acc1); S("unfocused_color", p.off);
    S("logo_color_1", p.text); S("logo_color_2", p.acc1); S("dynamic_logo_color_1", p.acc1); S("dynamic_logo_color_2", p.acc2);
    S("banner_version_text_color", p.sub); S("header_text_color", p.text); S("header_separator_color", p.acc1); S("top_separator_color", p.sep);
    S("clock_color", p.text); S("temperature_color", p.text); S("battery_color", p.acc2 == 0xFFFFFF ? p.on : p.acc2);
    S("battery_charging_color", p.on); S("battery_low_color", p.err);
    S("text_color", p.text); S("overlay_text_color", p.text); S("overlay_version_text_color", p.sub);
    S("package_text_color", p.text); S("package_version_text_color", p.sub);
    S("ult_overlay_text_color", p.on); S("ult_overlay_version_text_color", p.acc1);
    S("ult_package_text_color", p.on); S("ult_package_version_text_color", p.acc1);
    S("star_color", p.warn); S("separator_color", p.sep); A("separator_alpha", 15); S("text_separator_color", p.sep);
    S("default_overlay_color", p.text); S("default_package_color", p.text); S("default_script_color", p.acc1);
    S("selection_bg_color", p.selBg); A("selection_bg_alpha", p.selA); S("selection_text_color", p.selText);
    S("selection_value_text_color", p.acc1); S("selection_star_color", p.warn);
    S("highlight_color_1", p.acc1); S("highlight_color_2", p.acc2); S("highlight_color_3", p.warn); S("highlight_color_4", p.err);
    S("on_text_color", p.on); S("off_text_color", p.off); S("inprogress_text_color", p.warn); S("invalid_text_color", p.err); S("warning_text_color", p.err);
    S("click_color", p.click); A("click_alpha", 8); S("click_text_color", p.text); t.v["invert_bg_click_color"] = "false";
    S("progress_color", p.click); A("progress_alpha", 7);
    S("trackbar_full_color", p.on); S("trackbar_empty_color", p.sep); S("trackbar_slider_color", knob);
    S("trackbar_slider_border_color", p.sep); S("trackbar_slider_malleable_color", p.acc2);
    S("scrollbar_color", mix(p.sep, p.text, .25f)); S("scrollbar_wall_color", p.err);
    S("table_bg_color", p.panel); A("table_bg_alpha", 12); S("table_border_color", p.sep);
    S("table_section_text_color", p.text); S("table_info_text_color", p.on);
    S("healthy_ram_text_color", p.on); S("neutral_ram_text_color", p.warn); S("bad_ram_text_color", p.err);
    S("bottom_text_color", p.text); S("bottom_button_color", p.text); S("bottom_separator_color", p.sep);
    S("notification_border_color", p.acc1); S("notification_title_color", p.text); S("notification_text_color", p.text); S("notification_time_color", p.sub);
    t.name = lower(p.name); for (auto& ch : t.name) if (ch == ' ') ch = '_';
    return t;
}

// ---------------------------------------------------------------- rendering
static SDL_Renderer* R = nullptr;

static void setCol(Col c) { SDL_SetRenderDrawColor(R, c.r, c.g, c.b, c.a); }
static void fillRect(float x, float y, float w, float h, Col c) {
    if (c.a == 0 || w <= 0 || h <= 0) return;
    setCol(c); SDL_FRect r = {x, y, w, h}; SDL_RenderFillRectF(R, &r);
}
static SDL_Vertex vtx(float x, float y, Col c) { SDL_Vertex v; v.position = {x, y}; v.color = {c.r, c.g, c.b, c.a}; v.tex_coord = {0, 0}; return v; }
static void roundPath(std::vector<SDL_FPoint>& pts, float x, float y, float w, float h, float r) {
    pts.clear(); r = std::min(r, std::min(w, h) / 2); const int seg = 8;
    float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    float start[4] = {-90, 0, 90, 180};
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= seg; i++) {
            float a = (start[c] + 90.f * i / seg) * (float)M_PI / 180.f;
            pts.push_back({cx[c] + cosf(a) * r, cy[c] + sinf(a) * r});
        }
}
static void fillRound(float x, float y, float w, float h, float r, Col c) {
    if (c.a == 0 || w <= 0 || h <= 0) return;
    if (r < 1) { fillRect(x, y, w, h, c); return; }
    std::vector<SDL_FPoint> p; roundPath(p, x, y, w, h, r);
    std::vector<SDL_Vertex> v; SDL_FPoint ctr = {x + w / 2, y + h / 2};
    for (size_t i = 0; i < p.size(); i++) {
        const SDL_FPoint& a = p[i]; const SDL_FPoint& b = p[(i + 1) % p.size()];
        v.push_back(vtx(ctr.x, ctr.y, c)); v.push_back(vtx(a.x, a.y, c)); v.push_back(vtx(b.x, b.y, c));
    }
    SDL_RenderGeometry(R, nullptr, v.data(), (int)v.size(), nullptr, 0);
}
static void strokeRound(float x, float y, float w, float h, float r, float t, Col c) {
    if (c.a == 0) return;
    std::vector<SDL_FPoint> o, in; roundPath(o, x, y, w, h, r); roundPath(in, x + t, y + t, w - 2 * t, h - 2 * t, std::max(0.f, r - t));
    std::vector<SDL_Vertex> v;
    for (size_t i = 0; i < o.size(); i++) {
        size_t j = (i + 1) % o.size();
        v.push_back(vtx(o[i].x, o[i].y, c)); v.push_back(vtx(o[j].x, o[j].y, c)); v.push_back(vtx(in[i].x, in[i].y, c));
        v.push_back(vtx(in[i].x, in[i].y, c)); v.push_back(vtx(o[j].x, o[j].y, c)); v.push_back(vtx(in[j].x, in[j].y, c));
    }
    SDL_RenderGeometry(R, nullptr, v.data(), (int)v.size(), nullptr, 0);
}
static void fillCircle(float cx, float cy, float r, Col c) { fillRound(cx - r, cy - r, 2 * r, 2 * r, r, c); }
static void hGrad(float x, float y, float w, float h, Col a, Col b) {
    SDL_Vertex v[6] = {vtx(x, y, a), vtx(x + w, y, b), vtx(x, y + h, a), vtx(x, y + h, a), vtx(x + w, y, b), vtx(x + w, y + h, b)};
    SDL_RenderGeometry(R, nullptr, v, 6, nullptr, 0);
}
static void vGrad(float x, float y, float w, float h, Col a, Col b) {
    SDL_Vertex v[6] = {vtx(x, y, a), vtx(x + w, y, a), vtx(x, y + h, b), vtx(x, y + h, b), vtx(x + w, y, a), vtx(x + w, y + h, b)};
    SDL_RenderGeometry(R, nullptr, v, 6, nullptr, 0);
}
static void tri(float x1, float y1, float x2, float y2, float x3, float y3, Col c) {
    SDL_Vertex v[3] = {vtx(x1, y1, c), vtx(x2, y2, c), vtx(x3, y3, c)};
    SDL_RenderGeometry(R, nullptr, v, 3, nullptr, 0);
}
static void checker(float x, float y, float w, float h, float s) {
    fillRect(x, y, w, h, rgba(0xFFFFFF));
    for (float yy = 0; yy < h; yy += s)
        for (float xx = ((int)(yy / s) % 2) * s; xx < w; xx += 2 * s)
            fillRect(x + xx, y + yy, std::min(s, w - xx), std::min(s, h - yy), rgba(0xC8C8C8));
}
static void star(float cx, float cy, float r, Col c) {
    SDL_FPoint p[10];
    for (int i = 0; i < 10; i++) {
        float a = (float)M_PI * (i * 36 - 90) / 180.f, rr = i % 2 ? r * .45f : r;
        p[i] = {cx + cosf(a) * rr, cy + sinf(a) * rr};
    }
    for (int i = 0; i < 10; i++) { auto& a = p[i]; auto& b = p[(i + 1) % 10]; tri(cx, cy, a.x, a.y, b.x, b.y, c); }
}

// ---------------------------------------------------------------- text
struct Font {
    std::vector<unsigned char> ttf; const unsigned char* data = nullptr; stbtt_fontinfo info;
    struct Atlas { int px; SDL_Texture* tex = nullptr; std::vector<stbtt_packedchar> chars[3]; float ascent; };
    std::vector<Atlas> atlases;
    // ranges: ASCII, Latin-1, a few symbols
    static const int R0 = 32, N0 = 95, R1 = 160, N1 = 96;
    bool load(const unsigned char* d, size_t) { data = d; atlases.reserve(32); return stbtt_InitFont(&info, d, stbtt_GetFontOffsetForIndex(d, 0)) != 0; }
    Atlas* get(int px) {
        for (auto& a : atlases) if (a.px == px) return &a;
        Atlas a; a.px = px;
        int sz = px <= 22 ? 512 : 1024, ov = px <= 22 ? 2 : 1;
        std::vector<unsigned char> bmp(sz * sz);
        stbtt_pack_context pc; stbtt_PackBegin(&pc, bmp.data(), sz, sz, 0, 1, nullptr);
        stbtt_PackSetOversampling(&pc, ov, ov);
        static int extraCps[] = {0x2026, 0x2022, 0x2713, 0x2190, 0x2191, 0x2192, 0x2193};
        a.chars[0].resize(N0); a.chars[1].resize(N1); a.chars[2].resize(sizeof extraCps / sizeof(int));
        stbtt_pack_range rg[3] = {};
        rg[0].font_size = (float)px; rg[0].first_unicode_codepoint_in_range = R0; rg[0].num_chars = N0; rg[0].chardata_for_range = a.chars[0].data();
        rg[1].font_size = (float)px; rg[1].first_unicode_codepoint_in_range = R1; rg[1].num_chars = N1; rg[1].chardata_for_range = a.chars[1].data();
        rg[2].font_size = (float)px; rg[2].array_of_unicode_codepoints = extraCps; rg[2].num_chars = (int)(sizeof extraCps / sizeof(int)); rg[2].chardata_for_range = a.chars[2].data();
        stbtt_PackFontRanges(&pc, data, 0, rg, 3);
        stbtt_PackEnd(&pc);
        std::vector<Uint32> px32(sz * sz);
        for (int i = 0; i < sz * sz; i++) px32[i] = 0x00FFFFFF | ((Uint32)bmp[i] << 24);
        a.tex = SDL_CreateTexture(R, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, sz, sz);
        SDL_UpdateTexture(a.tex, nullptr, px32.data(), sz * 4);
        SDL_SetTextureBlendMode(a.tex, SDL_BLENDMODE_BLEND);
        int asc, desc, gap; stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
        a.ascent = asc * stbtt_ScaleForPixelHeight(&info, (float)px);
        atlases.push_back(a);
        return &atlases.back();
    }
    static int decode(const std::string& s, size_t& i) {
        unsigned char c = s[i++];
        if (c < 0x80) return c;
        int n = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : 3, cp = c & (0x3F >> n);
        while (n-- && i < s.size()) cp = (cp << 6) | (s[i++] & 0x3F);
        return cp;
    }
    stbtt_packedchar* glyph(Atlas* a, int cp, int& idx, int& set) {
        if (cp >= R0 && cp < R0 + N0) { set = 0; idx = cp - R0; }
        else if (cp >= R1 && cp < R1 + N1) { set = 1; idx = cp - R1; }
        else {
            static int extraCps[] = {0x2026, 0x2022, 0x2713, 0x2190, 0x2191, 0x2192, 0x2193};
            set = 2; idx = -1;
            for (int i = 0; i < 7; i++) if (extraCps[i] == cp) idx = i;
            if (idx < 0) { set = 0; idx = '?' - R0; }
        }
        return &a->chars[set][idx];
    }
    float width(const std::string& s, int px) {
        Atlas* a = get(px); float x = 0, y = 0; size_t i = 0;
        while (i < s.size()) {
            int cp = decode(s, i), idx, set; glyph(a, cp, idx, set);
            stbtt_aligned_quad q; stbtt_GetPackedQuad(a->chars[set].data(), 1, 1, idx, &x, &y, &q, 0);
        }
        return x;
    }
    // align: 0 left, 1 centre, 2 right. y is the top of the line box.
    float draw(const std::string& s, float x, float y, int px, Col c, int align = 0) {
        if (c.a == 0) return 0;
        Atlas* a = get(px);
        if (align) { float w = width(s, px); x -= align == 1 ? w / 2 : w; }
        SDL_SetTextureColorMod(a->tex, c.r, c.g, c.b); SDL_SetTextureAlphaMod(a->tex, c.a);
        int tw, th; SDL_QueryTexture(a->tex, nullptr, nullptr, &tw, &th);
        float cx = x, cy = y + a->ascent; size_t i = 0;
        while (i < s.size()) {
            int cp = decode(s, i), idx, set; glyph(a, cp, idx, set);
            stbtt_aligned_quad q; stbtt_GetPackedQuad(a->chars[set].data(), tw, th, idx, &cx, &cy, &q, 0);
            SDL_Rect src = {(int)lroundf(q.s0 * tw), (int)lroundf(q.t0 * th), (int)lroundf((q.s1 - q.s0) * tw), (int)lroundf((q.t1 - q.t0) * th)};
            SDL_FRect dst = {q.x0, q.y0, q.x1 - q.x0, q.y1 - q.y0};
            if (src.w > 0 && src.h > 0) SDL_RenderCopyF(R, a->tex, &src, &dst);
        }
        return cx - x;
    }
    std::string fit(const std::string& s, int px, float maxw) {
        if (width(s, px) <= maxw) return s;
        std::string t = s;
        while (!t.empty() && width(t + "\xE2\x80\xA6", px) > maxw) {
            // drop one UTF-8 character
            size_t i = t.size() - 1; while (i > 0 && (t[i] & 0xC0) == 0x80) i--; t.erase(i);
        }
        return t + "\xE2\x80\xA6";
    }
};
static Font F;

// ---------------------------------------------------------------- input
struct Input {
    bool up, down, left, right, a, b, x, y, l, r, zl, zr, plus, minus;
    bool holdL, holdR, holdZL, holdZR;
    bool tap; float tx, ty; bool drag; float dx, dy; bool touching;
};
static Input IN;
static Uint32 now() { return SDL_GetTicks(); }

struct Repeat {
    Uint32 t0 = 0, last = 0; bool was = false;
    bool step(bool held) {
        Uint32 t = now();
        if (!held) { was = false; return false; }
        if (!was) { was = true; t0 = last = t; return true; }
        Uint32 el = t - t0, gap = el > 1500 ? 25 : 70;
        if (el > 320 && t - last >= gap) { last = t; return true; }
        return false;
    }
};
static Repeat repU, repD, repL, repR;

#ifdef __SWITCH__
static PadState pad;
#endif
static std::vector<std::string> scriptKeys; // desktop test harness
static size_t scriptPos = 0;

static void pollInput(bool& quit) {
    Input n = {}; n.touching = IN.touching; n.tx = IN.tx; n.ty = IN.ty;
    bool hu = false, hd = false, hl = false, hr = false;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) quit = true;
#ifdef __SWITCH__
        if (e.type == SDL_FINGERDOWN) { n.touching = true; n.tap = true; n.tx = e.tfinger.x * W; n.ty = e.tfinger.y * H; }
        if (e.type == SDL_FINGERMOTION) { n.drag = true; n.dx = e.tfinger.x * W; n.dy = e.tfinger.y * H; }
        if (e.type == SDL_FINGERUP) n.touching = false;
#else
        if (e.type == SDL_MOUSEBUTTONDOWN) { n.touching = true; n.tap = true; n.tx = (float)e.button.x; n.ty = (float)e.button.y; }
        if (e.type == SDL_MOUSEMOTION && IN.touching) { n.drag = true; n.dx = (float)e.motion.x; n.dy = (float)e.motion.y; }
        if (e.type == SDL_MOUSEBUTTONUP) n.touching = false;
        if (e.type == SDL_KEYDOWN && !e.key.repeat) {
            switch (e.key.keysym.sym) {
                case SDLK_RETURN: case SDLK_SPACE: n.a = true; break;
                case SDLK_BACKSPACE: case SDLK_ESCAPE: n.b = true; break;
                case SDLK_x: n.x = true; break; case SDLK_y: n.y = true; break;
                case SDLK_q: n.l = true; break; case SDLK_e: n.r = true; break;
                case SDLK_1: n.zl = true; break; case SDLK_3: n.zr = true; break;
                case SDLK_p: n.plus = true; break; case SDLK_m: n.minus = true; break;
                default: break;
            }
        }
#endif
    }
#ifdef __SWITCH__
    padUpdate(&pad);
    u64 d = padGetButtonsDown(&pad), h = padGetButtons(&pad);
    n.a = d & HidNpadButton_A; n.b = d & HidNpadButton_B; n.x = d & HidNpadButton_X; n.y = d & HidNpadButton_Y;
    n.l = d & HidNpadButton_L; n.r = d & HidNpadButton_R; n.zl = d & HidNpadButton_ZL; n.zr = d & HidNpadButton_ZR;
    n.plus = d & HidNpadButton_Plus; n.minus = d & HidNpadButton_Minus;
    n.holdZL = h & HidNpadButton_ZL; n.holdZR = h & HidNpadButton_ZR;
    hu = h & HidNpadButton_AnyUp; hd = h & HidNpadButton_AnyDown; hl = h & HidNpadButton_AnyLeft; hr = h & HidNpadButton_AnyRight;
#else
    const Uint8* ks = SDL_GetKeyboardState(nullptr);
    hu = ks[SDL_SCANCODE_UP]; hd = ks[SDL_SCANCODE_DOWN]; hl = ks[SDL_SCANCODE_LEFT]; hr = ks[SDL_SCANCODE_RIGHT];
    n.holdZL = ks[SDL_SCANCODE_1]; n.holdZR = ks[SDL_SCANCODE_3];
    // scripted test input: one token per frame
    if (scriptPos < scriptKeys.size()) {
        const std::string& k = scriptKeys[scriptPos++];
        if (k == "u") n.up = true; else if (k == "d") n.down = true; else if (k == "l") n.left = true; else if (k == "r") n.right = true;
        else if (k == "A") n.a = true; else if (k == "B") n.b = true; else if (k == "X") n.x = true; else if (k == "Y") n.y = true;
        else if (k == "L") n.l = true; else if (k == "R") n.r = true; else if (k == "ZL") n.zl = true; else if (k == "ZR") n.zr = true;
        else if (k == "-") n.minus = true; else if (k == "+") n.plus = true;
        else if (k.size() > 1 && k[0] == 't') { float x, y; if (sscanf(k.c_str() + 1, "%f,%f", &x, &y) == 2) { n.tap = true; n.tx = x; n.ty = y; } }
    }
#endif
    n.up = n.up || repU.step(hu); n.down = n.down || repD.step(hd); n.left = n.left || repL.step(hl); n.right = n.right || repR.step(hr);
    n.holdL = hl; n.holdR = hr;
    IN = n;
}

static bool keyboard(const char* header, const std::string& initial, std::string& out) {
#ifdef __SWITCH__
    SwkbdConfig kbd; char buf[64] = {0};
    if (R_FAILED(swkbdCreate(&kbd, 0))) return false;
    swkbdConfigMakePresetDefault(&kbd);
    swkbdConfigSetHeaderText(&kbd, header);
    swkbdConfigSetGuideText(&kbd, "Letters, numbers, - and _");
    swkbdConfigSetInitialText(&kbd, initial.c_str());
    swkbdConfigSetStringLenMax(&kbd, 40);
    Result rc = swkbdShow(&kbd, buf, sizeof buf);
    swkbdClose(&kbd);
    if (R_FAILED(rc) || !buf[0]) return false;
    out = buf; return true;
#else
    (void)header; out = initial + "_2"; return true;
#endif
}

static std::string safeName(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (isalnum((unsigned char)c) || c == '-' || c == '_') o += (char)tolower((unsigned char)c);
        else if (c == ' ' && !o.empty() && o.back() != '_') o += '_';
    }
    while (!o.empty() && o.back() == '_') o.pop_back();
    return o.empty() ? "my_theme" : o;
}

// ---------------------------------------------------------------- app state
enum Tab { TAB_COLOURS, TAB_PRESETS, TAB_THEMES, TAB_N };
static const char* TAB_NAMES[] = {"Colours", "Presets", "Themes"};

struct Hit { SDL_FRect r; std::function<void()> fn; };
struct Mark { std::string key; SDL_FRect r; };

struct App {
    Theme t, saved;
    bool hasSaved = false;
    std::vector<Theme> undo, redo;
    std::vector<std::string> undoLabel, redoLabel;
    int tab = TAB_COLOURS;
    int col = 1, grp = 0; int keyIdx[32] = {0}; float keyScroll[32] = {0}; float grpScroll = 0;
    int presetIdx = 0, themeRow = 0; float themeScroll = 0;
    std::vector<std::string> files;
    // editor
    bool edOpen = false; std::string edKey; Theme edBefore; int edRow = 0; bool edRGB = false; int edQuick = 0;
    float eh = 0, es = 0, el = 0; // hsl kept separately so hue survives greys
    // confirm dialog
    bool cfOpen = false; std::string cfTitle, cfText; std::function<void()> cfYes;
    // toast
    std::string toast; Uint32 toastT = 0;
    std::vector<Hit> hits; std::vector<Mark> marks;
    bool quit = false;
    Uint32 frame = 0;

    std::vector<int> groupKeys(int g) const { std::vector<int> r; for (int i = 0; i < NKEYS; i++) if (KEYS[i].group == g) r.push_back(i); return r; }
    const KeyDef* curKey() const { auto ks = groupKeys(grp); if (ks.empty()) return nullptr; return &KEYS[ks[clampi(keyIdx[grp], 0, (int)ks.size() - 1)]]; }
    void say(const std::string& s) { toast = s; toastT = now(); }
    bool dirty() const { return !hasSaved || !(t == saved); }

    void commit(const Theme& before, const std::string& label) {
        if (before == t) return;
        undo.push_back(before); undoLabel.push_back(label);
        if (undo.size() > 200) { undo.erase(undo.begin()); undoLabel.erase(undoLabel.begin()); }
        redo.clear(); redoLabel.clear();
        saveDraft();
    }
    void doUndo() {
        if (undo.empty()) { say("Nothing to undo."); return; }
        redo.push_back(t); redoLabel.push_back(undoLabel.back());
        t = undo.back(); undo.pop_back(); say("Undone: " + undoLabel.back()); undoLabel.pop_back(); saveDraft();
    }
    void doRedo() {
        if (redo.empty()) { say("Nothing to redo."); return; }
        undo.push_back(t); undoLabel.push_back(redoLabel.back());
        t = redo.back(); redo.pop_back(); say("Redone: " + redoLabel.back()); redoLabel.pop_back(); saveDraft();
    }
    void saveDraft() { mkdirs(STUDIO_DIR); writeFile(DRAFT_FILE, serialize(t)); }

    void scanFiles() {
        files.clear();
        if (DIR* d = opendir(THEMES_DIR.c_str())) {
            while (dirent* e = readdir(d)) {
                std::string n = e->d_name;
                if (n.size() > 4 && lower(n.substr(n.size() - 4)) == ".ini") files.push_back(n.substr(0, n.size() - 4));
            }
            closedir(d);
        }
        std::sort(files.begin(), files.end());
    }
    bool saveTo(const std::string& path) { mkdirs(path.substr(0, path.find_last_of('/') + 1)); return writeFile(path, serialize(t)); }
    void saveTheme(bool andApply) {
        std::string p = THEMES_DIR + t.name + ".ini";
        if (!saveTo(p)) { say("Couldn't write to the SD card."); return; }
        saved = t; hasSaved = true; scanFiles();
        if (andApply) {
            if (!saveTo(ACTIVE_THEME)) { say("Saved, but couldn't apply it."); return; }
            say("Applied! Reopen Ultrahand, or restart, to see it.");
        } else say("Saved as " + t.name + ".ini");
    }
    void loadFile(const std::string& name) {
        std::string txt; Theme n; n.name = name; int hits = 0;
        if (!readFile(THEMES_DIR + name + ".ini", txt) || !parseTheme(txt, n, &hits)) { say("Couldn't read " + name + ".ini"); return; }
        Theme before = t; t = n; t.name = name; saved = t; hasSaved = true; commit(before, "Opened " + name);
        say("Opened " + name + ".ini (" + std::to_string(hits) + " settings)");
    }

    void start() {
        t = defaultTheme(); scanFiles();
        std::string txt;
        if (readFile(DRAFT_FILE, txt) && parseTheme(txt, t)) {
            if (fileExists(THEMES_DIR + t.name + ".ini")) { std::string s; Theme st; st.name = t.name; if (readFile(THEMES_DIR + t.name + ".ini", s) && parseTheme(s, st)) { st.name = t.name; saved = st; hasSaved = true; } }
            say("Welcome back. Your last session was restored.");
        } else if (readFile(ACTIVE_THEME, txt) && parseTheme(txt, t)) {
            t.name = "my_theme"; say("Loaded the theme Ultrahand is using now.");
        } else say("Starting from Ultrahand's default theme.");
    }

    // ------------------------------------------------ editor
    void openEditor(const std::string& k) {
        if (ktype(k) == KT_BOOL) {
            Theme b = t; t.v[k] = t.flag(k) ? "false" : "true"; commit(b, std::string(k) + " toggled"); return;
        }
        edOpen = true; edKey = k; edBefore = t; edRow = 0;
        rgb2hsl(t.col(k), eh, es, el);
    }
    bool edHasAlpha() const { return PAIR.count(edKey) > 0; }
    int edRows() const { return 3 + (edHasAlpha() ? 1 : 0) + 1; }
    void edSetHSL() { t.v[edKey] = hex6(hsl2rgb(eh, es, el)); }
    void edSetRGB(int r, int g, int b) { Uint32 c = (Uint32)(clampi(r, 0, 255) << 16 | clampi(g, 0, 255) << 8 | clampi(b, 0, 255)); t.v[edKey] = hex6(c); float h; rgb2hsl(c, h, es, el); if (es > 0.5f) eh = h; }
    void edAdjust(int row, float delta) {
        Uint32 c = t.col(edKey); int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        if (row < 3) {
            if (edRGB) { int* p[3] = {&r, &g, &b}; *p[row] = clampi(*p[row] + (int)delta, 0, 255); edSetRGB(r, g, b); }
            else { if (row == 0) eh = fmodf(eh + delta + 360.f, 360.f); else if (row == 1) es = clampf(es + delta, 0, 100); else el = clampf(el + delta, 0, 100); edSetHSL(); }
        } else if (row == 3 && edHasAlpha()) {
            const std::string& ak = PAIR.at(edKey); t.v[ak] = std::to_string(clampi(t.alpha(ak) + (delta > 0 ? 1 : -1), 0, 15));
        }
    }
    void edSetFrac(int row, float f) { // touch dragging
        f = clampf(f, 0, 1);
        Uint32 c = t.col(edKey); int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        if (row < 3) {
            if (edRGB) { int* p[3] = {&r, &g, &b}; *p[row] = (int)lroundf(f * 255); edSetRGB(r, g, b); }
            else { if (row == 0) eh = f * 359.f; else if (row == 1) es = f * 100; else el = f * 100; edSetHSL(); }
        } else if (row == 3 && edHasAlpha()) t.v[PAIR.at(edKey)] = std::to_string((int)lroundf(f * 15));
    }
    void closeEditor(bool keep) {
        if (keep) { const KeyDef* kd = findKey(edKey); commit(edBefore, std::string(kd ? kd->label : edKey.c_str()) + " changed"); }
        else t = edBefore;
        edOpen = false;
    }
    const KeyDef* findKey(const std::string& k) const { for (int i = 0; i < NKEYS; i++) if (k == KEYS[i].key) return &KEYS[i]; return nullptr; }
    void focusKey(const std::string& k) {
        for (int i = 0; i < NKEYS; i++) if (k == KEYS[i].key) {
            tab = TAB_COLOURS; grp = KEYS[i].group; col = 1;
            auto ks = groupKeys(grp); for (size_t j = 0; j < ks.size(); j++) if (ks[j] == i) keyIdx[grp] = (int)j;
            return;
        }
    }
    void confirm(const std::string& title, const std::string& text, std::function<void()> yes) { cfOpen = true; cfTitle = title; cfText = text; cfYes = yes; }
};
static App A;

// quick colours offered in the editor
static const Uint32 QUICK[] = {0xFFFFFF, 0xC8C8C8, 0x808080, 0x404040, 0x000000, 0xFF3CAC, 0xFF4F3A, 0xFF7A1A, 0xFFD166, 0x9BF06A, 0x00F5D4, 0x3FA9F5, 0x7C5CFF, 0xB48CFF};
static const int NQUICK = sizeof QUICK / sizeof QUICK[0];

// ---------------------------------------------------------------- UI palette
static const Col UI_BG = rgba(0x101114), UI_PANE = rgba(0x17191C), UI_CARD = rgba(0x1F2226), UI_CARD2 = rgba(0x272B30),
    UI_INK = rgba(0xEEF0F2), UI_MUTE = rgba(0x9AA0A8), UI_LINE = rgba(0x2C3036), UI_ACC = rgba(0xFF4F3A), UI_OK = rgba(0x3DDC97);

static void hit(float x, float y, float w, float h, std::function<void()> fn) { A.hits.push_back({{x, y, w, h}, fn}); }
static void mark(const char* key, float x, float y, float w, float h) { A.marks.push_back({key, {x, y, w, h}}); }
static float pulse(float speed = 1.f) { return 0.5f + 0.5f * sinf(now() / 1000.f * 3.14159f * speed); }

static void buttonGlyph(float x, float y, const char* b, Col ring, Col txt, int px = 15) {
    float r = px * .78f;
    strokeRound(x, y - r, 2 * r, 2 * r, r, 1.6f, ring);
    F.draw(b, x + r, y - r + (2 * r - px * 1.2f) / 2 + 1, px, txt, 1);
}

// ---------------------------------------------------------------- preview (the overlay itself)
static void drawBackdrop() {
    vGrad(0, 0, PW, H * .55f, rgba(0xFF9A6B), rgba(0x7A4FD1));
    vGrad(0, H * .55f, PW, H * .45f, rgba(0x24305E), rgba(0x101A33));
    fillCircle(PW * .78f, H * .2f, 34, rgba(0xFFD88A));
    for (int i = -1; i < 5; i++) tri(i * 110.f, H * .62f, i * 110.f + 55, H * .44f, i * 110.f + 110, H * .62f, rgba(0x2B1D4F));
    fillRect(0, H * .62f, PW, H * .38f, rgba(0x2B1D4F));
    for (int i = 0; i < 12; i++) fillRect(i * 40.f, H * .8f, 40, H * .2f, rgba(i % 2 ? 0x357A42 : 0x3C8A4A));
}

static void drawPreview() {
    const Theme& T = A.t;
    drawBackdrop();
    fillRect(0, 0, PW, H, T.ca("bg_color")); mark("bg_color", 0, 0, PW, H);

    // logo + version
    float lx = 22, ly = 22;
    float w1 = F.draw("Ultra", lx, ly, 44, T.c("logo_color_1")); mark("logo_color_1", lx, ly, w1, 50);
    float w2 = F.draw("hand", lx + w1, ly, 44, T.c("logo_color_2")); mark("logo_color_2", lx + w1, ly, w2, 50);
    F.draw("Ultrahand Overlay", lx + 2, ly + 52, 16, T.c("banner_version_text_color")); mark("banner_version_text_color", lx, ly + 50, 150, 22);

    // status widget
    float wx = 300, wy = 18, ww = 132, wh = 62;
    fillRound(wx, wy, ww, wh, 8, T.ca("widget_backdrop_color")); strokeRound(wx, wy, ww, wh, 8, 1.5f, T.c("widget_border_color"));
    mark("widget_backdrop_color", wx, wy, ww, wh); mark("widget_border_color", wx, wy, ww, wh);
    F.draw("21:47", wx + ww - 10, wy + 6, 20, T.c("clock_color"), 2); mark("clock_color", wx + 60, wy + 4, 64, 24);
    F.draw("41\xC2\xB0" "C", wx + 10, wy + 34, 16, T.c("temperature_color")); mark("temperature_color", wx + 8, wy + 32, 46, 22);
    F.draw("87%", wx + ww - 10, wy + 34, 16, T.c("battery_color"), 2); mark("battery_color", wx + 84, wy + 32, 40, 22);
    fillRect(18, 104, PW - 36, 2, T.c("top_separator_color")); mark("top_separator_color", 18, 102, PW - 36, 6);

    // list
    float y = 112; const float rowH = 48;
    auto sep = [&](float yy) { fillRect(18, yy, PW - 36, 1.5f, T.ca("separator_color")); mark("separator_color", 18, yy - 2, PW - 36, 5); };
    auto header = [&](const char* s, float yy) {
        fillRect(20, yy + 8, 4, 20, T.c("header_separator_color")); mark("header_separator_color", 18, yy + 8, 8, 26);
        float w = F.draw(s, 32, yy + 6, 19, T.c("header_text_color")); mark("header_text_color", 30, yy + 6, w + 4, 28);
    };
    // selected item (pulsing outline)
    bool clickDemo = A.tab == TAB_COLOURS && A.grp == 6; // Clicks & progress group
    header("Overlays", y); y += 36;
    // row 1
    F.draw("Status Monitor", 32, y + 11, 21, T.c("overlay_text_color")); mark("overlay_text_color", 30, y + 8, 170, 30);
    F.draw("1.1.4", PW - 32, y + 14, 17, T.c("overlay_version_text_color"), 2); mark("overlay_version_text_color", PW - 80, y + 10, 50, 26);
    star(PW - 102, y + 24, 9, T.c("star_color")); mark("star_color", PW - 112, y + 18, 20, 20);
    y += rowH; sep(y);
    // row 2 selected
    {
        float x0 = 14, w0 = PW - 28, h0 = rowH - 4, y0 = y + 2;
        fillRect(x0, y0, w0, h0, T.ca("selection_bg_color")); mark("selection_bg_color", x0, y0, w0, h0);
        if (clickDemo) {
            Uint32 cc = T.col("click_color"); if (T.flag("invert_bg_click_color")) cc = 0xFFFFFF ^ cc;
            fillRect(x0, y0, w0, h0, rgba(cc, (Uint8)(T.alpha("click_alpha") * 17))); mark("click_color", x0, y0, w0, h0);
        }
        float p = pulse(.8f);
        Uint32 hc = mix(T.col("highlight_color_1"), T.col("highlight_color_2"), p);
        strokeRound(x0, y0, w0, h0, 2, 3.5f, rgba(hc)); mark("highlight_color_1", x0, y0, w0, h0); mark("highlight_color_2", x0, y0, w0, h0);
        Col tc = clickDemo ? T.c("click_text_color") : T.c("selection_text_color");
        float w = F.draw("sys-clk", 32, y + 11, 21, tc); mark(clickDemo ? "click_text_color" : "selection_text_color", 30, y + 12, w + 4, 30);
        F.draw("2.0.1", PW - 32, y + 14, 17, T.c("selection_value_text_color"), 2); mark("selection_value_text_color", PW - 80, y + 10, 50, 26);
        star(PW - 102, y + 24, 9, T.c("selection_star_color")); mark("selection_star_color", PW - 112, y + 18, 20, 20);
    }
    y += rowH; sep(y);
    F.draw("Edizon", 32, y + 11, 21, T.c("ult_overlay_text_color")); mark("ult_overlay_text_color", 30, y + 12, 90, 30);
    F.draw("3.2.0", PW - 32, y + 14, 17, T.c("ult_overlay_version_text_color"), 2); mark("ult_overlay_version_text_color", PW - 80, y + 10, 50, 26);
    y += rowH; sep(y);
    header("Packages", y); y += 36;
    // package row with progress fill
    {
        if (clickDemo) { fillRect(14, y + 2, (PW - 28) * .6f, rowH - 4, T.ca("progress_color")); mark("progress_color", 14, y + 2, (PW - 28) * .6f, rowH - 4); }
        F.draw("Tools package", 32, y + 11, 21, T.c("package_text_color")); mark("package_text_color", 30, y + 12, 160, 30);
        F.draw("Downloading\xE2\x80\xA6", PW - 32, y + 14, 17, T.c("inprogress_text_color"), 2); mark("inprogress_text_color", PW - 160, y + 14, 130, 26);
    }
    y += rowH; sep(y);
    F.draw("Fan curve", 32, y + 11, 21, T.c("text_color")); mark("text_color", 30, y + 12, 110, 30);
    F.draw("On", PW - 32, y + 14, 17, T.c("on_text_color"), 2); mark("on_text_color", PW - 62, y + 14, 34, 26);
    y += rowH; sep(y);
    F.draw("Auto boost", 32, y + 11, 21, T.c("text_color")); mark("text_color", 30, y + 12, 120, 30);
    F.draw("Off", PW - 32, y + 14, 17, T.c("off_text_color"), 2); mark("off_text_color", PW - 66, y + 14, 38, 26);
    y += rowH; sep(y);
    F.draw("Remove mods", 32, y + 11, 21, T.c("ult_package_text_color")); mark("ult_package_text_color", 30, y + 12, 150, 30);
    F.draw("Failed", PW - 32, y + 14, 17, T.c("invalid_text_color"), 2); mark("invalid_text_color", PW - 90, y + 14, 62, 26);
    y += rowH; sep(y);
    // trackbar
    {
        F.draw("Brightness", 32, y + 4, 19, T.c("text_color"));
        float tx = 32, tw = PW - 64, ty = y + 36, f = .6f;
        bool adj = A.tab == TAB_COLOURS && A.grp == 7 && A.curKey() && std::string(A.curKey()->key) == "trackbar_slider_malleable_color";
        fillRound(tx, ty - 4, tw, 8, 4, T.c("trackbar_empty_color")); mark("trackbar_empty_color", tx + tw * f, ty - 6, tw * (1 - f), 12);
        fillRound(tx, ty - 4, tw * f, 8, 4, T.c("trackbar_full_color")); mark("trackbar_full_color", tx, ty - 6, tw * f, 12);
        fillCircle(tx + tw * f, ty, 13, T.c("trackbar_slider_border_color")); mark("trackbar_slider_border_color", tx + tw * f - 14, ty - 14, 28, 28);
        fillCircle(tx + tw * f, ty, 10.5f, T.c(adj ? "trackbar_slider_malleable_color" : "trackbar_slider_color"));
        mark("trackbar_slider_color", tx + tw * f - 12, ty - 12, 24, 24); mark("trackbar_slider_malleable_color", tx + tw * f - 12, ty - 12, 24, 24);
        y += 56;
    }
    // info table
    {
        float tx = 18, tw = PW - 36, th = 64;
        fillRound(tx, y, tw, th, 6, T.ca("table_bg_color")); strokeRound(tx, y, tw, th, 6, 1.5f, T.c("table_border_color"));
        mark("table_bg_color", tx, y, tw, th); mark("table_border_color", tx, y, tw, th);
        F.draw("System", tx + 14, y + 7, 17, T.c("table_section_text_color")); mark("table_section_text_color", tx + 12, y + 5, 70, 22);
        F.draw("CPU 1785 MHz", tx + tw - 14, y + 7, 16, T.c("table_info_text_color"), 2); mark("table_info_text_color", tx + tw - 130, y + 5, 118, 22);
        F.draw("RAM free", tx + 14, y + 35, 16, T.c("text_color"));
        F.draw("2.1 GB", tx + tw - 160, y + 35, 16, T.c("healthy_ram_text_color"), 2); mark("healthy_ram_text_color", tx + tw - 214, y + 33, 56, 22);
        F.draw("640 MB", tx + tw - 87, y + 35, 16, T.c("neutral_ram_text_color"), 2); mark("neutral_ram_text_color", tx + tw - 142, y + 33, 58, 22);
        F.draw("96 MB", tx + tw - 14, y + 35, 16, T.c("bad_ram_text_color"), 2); mark("bad_ram_text_color", tx + tw - 62, y + 33, 50, 22);
    }
    // scrollbar
    {
        bool wall = A.tab == TAB_COLOURS && A.curKey() && std::string(A.curKey()->key) == "scrollbar_wall_color";
        fillRound(PW - 9, 120, 4, 260, 2, T.c(wall && pulse(1.5f) > .5f ? "scrollbar_wall_color" : "scrollbar_color"));
        mark("scrollbar_color", PW - 12, 118, 10, 264); mark("scrollbar_wall_color", PW - 12, 118, 10, 264);
    }
    // footer
    fillRect(18, H - 60, PW - 36, 1.5f, T.c("bottom_separator_color")); mark("bottom_separator_color", 18, H - 62, PW - 36, 6);
    buttonGlyph(30, H - 30, "B", T.c("bottom_button_color"), T.c("bottom_button_color"));
    F.draw("Back", 60, H - 42, 19, T.c("bottom_text_color"));
    buttonGlyph(140, H - 30, "A", T.c("bottom_button_color"), T.c("bottom_button_color"));
    F.draw("OK", 170, H - 42, 19, T.c("bottom_text_color"));
    mark("bottom_button_color", 26, H - 46, 30, 32); mark("bottom_button_color", 136, H - 46, 30, 32);
    mark("bottom_text_color", 58, H - 44, 56, 26); mark("bottom_text_color", 168, H - 44, 36, 26);

    // notification demo when that group is open
    if (A.tab == TAB_COLOURS && A.grp == 10) {
        float nx = 20, ny = 96, nw = PW - 40, nh = 86;
        fillRound(nx, ny, nw, nh, 10, rgba(T.col("bg_color"), 245)); strokeRound(nx, ny, nw, nh, 10, 2, T.c("notification_border_color"));
        mark("notification_border_color", nx, ny, nw, nh);
        F.draw("Download finished", nx + 16, ny + 12, 19, T.c("notification_title_color")); mark("notification_title_color", nx + 14, ny + 10, 190, 26);
        F.draw("now", nx + nw - 16, ny + 14, 15, T.c("notification_time_color"), 2); mark("notification_time_color", nx + nw - 50, ny + 12, 40, 22);
        F.draw("Theme pack was installed.", nx + 16, ny + 46, 17, T.c("notification_text_color")); mark("notification_text_color", nx + 14, ny + 44, 230, 24);
    }
}

// Outline everything in the preview that the focused colour paints.
static void drawFocusMarks(const std::string& key) {
    float p = pulse(1.2f); bool any = false;
    for (auto& m : A.marks) if (m.key == key) {
        any = true;
        strokeRound(m.r.x - 3, m.r.y - 3, m.r.w + 6, m.r.h + 6, 6, 2.5f, withA(UI_ACC, (int)(140 + 115 * p)));
    }
    if (!any) {
        fillRound(14, H / 2 - 40, PW - 28, 80, 12, rgba(0x000000, 200));
        F.draw("Not shown in this preview", PW / 2, H / 2 - 26, 20, UI_INK, 1);
        F.draw("Used in other Ultrahand screens.", PW / 2, H / 2 + 4, 16, UI_MUTE, 1);
    }
}

// ---------------------------------------------------------------- panels
static const float RX = PW + 24, RW = W - PW - 48; // right panel content box

static void swatch(float x, float y, float w, float h, Uint32 c, int a15, float rad = 8) {
    if (a15 < 15) { checker(x, y, w, h, 7); }
    fillRound(x, y, w, h, rad, rgba(c, (Uint8)(a15 * 17)));
    strokeRound(x, y, w, h, rad, 1, rgba(0xFFFFFF, 40));
}

static void drawTopBar() {
    fillRect(PW, 0, W - PW, 64, UI_PANE);
    F.draw("Ultrahand Theme Studio", RX, 18, 24, UI_INK);
    std::string nm = A.t.name + ".ini";
    float nw = F.draw(F.fit(nm, 18, 260), W - 24, 22, 18, UI_INK, 2);
    fillCircle(W - 34 - nw, 33, 5, A.dirty() ? rgba(0xFFB547) : UI_OK);
    // tabs
    float tx = RX; float ty = 76;
    buttonGlyph(tx, ty + 20, "L", UI_MUTE, UI_MUTE, 13); tx += 34;
    for (int i = 0; i < TAB_N; i++) {
        float w = F.width(TAB_NAMES[i], 18) + 32;
        bool on = A.tab == i;
        fillRound(tx, ty, w, 40, 20, on ? UI_INK : UI_CARD);
        F.draw(TAB_NAMES[i], tx + w / 2, ty + 9, 18, on ? UI_BG : UI_INK, 1);
        int idx = i; hit(tx, ty, w, 40, [idx] { A.tab = idx; });
        tx += w + 8;
    }
    buttonGlyph(tx + 2, ty + 20, "R", UI_MUTE, UI_MUTE, 13);
    fillRect(PW, 128, W - PW, 1, UI_LINE);
}

static void drawFooter(const std::vector<std::pair<std::string, std::string>>& hints) {
    fillRect(PW, H - 56, W - PW, 56, UI_PANE); fillRect(PW, H - 56, W - PW, 1, UI_LINE);
    float x = W - 24;
    for (int i = (int)hints.size() - 1; i >= 0; i--) {
        float tw = F.width(hints[i].second, 17);
        x -= tw; F.draw(hints[i].second, x, H - 39, 17, UI_INK);
        const std::string& b = hints[i].first;
        if (b.size() <= 2 && b != "+/-") { x -= 32; buttonGlyph(x, H - 28, b.c_str(), UI_INK, UI_INK, 13); x -= 18; }
        else { float bw = F.width(b, 15) + 14; x -= bw + 6; fillRound(x, H - 40, bw, 24, 12, UI_CARD2); F.draw(b, x + bw / 2, H - 37, 15, UI_INK, 1); x -= 18; }
    }
    bool showToast = !A.toast.empty() && now() - A.toastT < 4000;
    if (!A.edOpen && A.tab == TAB_COLOURS && A.col == 1) if (const KeyDef* kd = A.curKey()) if (kd->tip[0]) F.draw(F.fit(kd->tip, 16, x - RX - 20), RX, H - 38, 16, UI_MUTE);
    if (showToast) {
        float a = std::min(1.f, (4000 - (now() - A.toastT)) / 400.f);
        std::string t = F.fit(A.toast, 18, RW - 60);
        float tw = F.width(t, 18) + 40, tx = PW + (W - PW - tw) / 2, ty = H - 56 - 58;
        fillRound(tx, ty, tw, 44, 22, withA(rgba(0x2B2F35), (int)(245 * a)));
        strokeRound(tx, ty, tw, 44, 22, 1.5f, withA(UI_ACC, (int)(200 * a)));
        F.draw(t, tx + 20, ty + 11, 18, withA(UI_INK, (int)(255 * a)));
    }
}

static void drawColours() {
    // groups column
    float gx = RX, gy = 140, gw = 232, gh = H - 56 - gy - 12, rowH = 44;
    float target = std::max(0.f, A.grp * rowH - gh / 2 + rowH);
    A.grpScroll += (std::min(target, NGROUPS * rowH - gh > 0 ? NGROUPS * rowH - gh : 0.f) - A.grpScroll) * .3f;
    SDL_Rect clip = {(int)gx - 4, (int)gy, (int)gw + 8, (int)gh}; SDL_RenderSetClipRect(R, &clip);
    for (int g = 0; g < NGROUPS; g++) {
        float y = gy + g * rowH - A.grpScroll;
        bool sel = g == A.grp;
        if (sel) fillRound(gx, y, gw, rowH - 4, 10, A.col == 0 ? UI_CARD2 : UI_CARD);
        if (sel && A.col == 0) strokeRound(gx, y, gw, rowH - 4, 10, 2.5f, UI_ACC);
        F.draw(F.fit(GROUPS[g], 18, gw - 24), gx + 14, y + 9, 18, sel ? UI_INK : UI_MUTE);
        int gi = g; hit(gx, y, gw, rowH - 4, [gi] { if (A.grp == gi) A.col = 1; else { A.grp = gi; A.col = 0; } });
    }
    SDL_RenderSetClipRect(R, nullptr);

    // keys column
    auto ks = A.groupKeys(A.grp);
    float kx = gx + gw + 16, kw = RX + RW - kx, kRow = 62;
    int ki = clampi(A.keyIdx[A.grp], 0, (int)ks.size() - 1); A.keyIdx[A.grp] = ki;
    float maxScroll = std::max(0.f, ks.size() * kRow - gh);
    float tgt = clampf(ki * kRow - gh / 2 + kRow, 0, maxScroll);
    A.keyScroll[A.grp] += (tgt - A.keyScroll[A.grp]) * .3f;
    clip = {(int)kx - 4, (int)gy, (int)kw + 8, (int)gh}; SDL_RenderSetClipRect(R, &clip);
    for (size_t i = 0; i < ks.size(); i++) {
        const KeyDef& kd = KEYS[ks[i]];
        float y = gy + i * kRow - A.keyScroll[A.grp];
        if (y > gy + gh || y + kRow < gy) continue;
        bool sel = (int)i == ki;
        fillRound(kx, y, kw, kRow - 6, 12, sel ? UI_CARD2 : UI_CARD);
        if (sel && A.col == 1) strokeRound(kx, y, kw, kRow - 6, 12, 2.5f, UI_ACC);
        KType kt = ktype(kd.key);
        if (kt == KT_BOOL) {
            bool on = A.t.flag(kd.key);
            fillRound(kx + 12, y + 14, 48, 28, 14, on ? UI_ACC : rgba(0x4A4F57));
            fillCircle(kx + (on ? 46 : 26), y + 28, 11, UI_INK);
        } else {
            auto pr = PAIR.find(kd.key);
            swatch(kx + 12, y + 8, 40, 40, A.t.col(kd.key), pr == PAIR.end() ? 15 : A.t.alpha(pr->second));
        }
        F.draw(F.fit(kd.label, 19, kw - 200), kx + 72, y + 8, 19, UI_INK);
        F.draw(F.fit(kd.key, 14, kw - 200), kx + 72, y + 33, 14, UI_MUTE);
        std::string val = kt == KT_BOOL ? (A.t.flag(kd.key) ? "On" : "Off") : "#" + hex6(A.t.col(kd.key));
        auto pr = PAIR.find(kd.key);
        if (pr != PAIR.end()) val += "  " + std::to_string((A.t.alpha(pr->second) * 100 + 7) / 15) + "%";
        if (A.t.v.at(kd.key) != kd.def) fillCircle(kx + kw - 14, y + 18, 4, UI_ACC);
        F.draw(val, kx + kw - 26, y + 17, 16, UI_MUTE, 2);
        int ii = (int)i; hit(kx, y, kw, kRow - 6, [ii, kd] { if (A.col == 1 && A.keyIdx[A.grp] == ii) A.openEditor(kd.key); else { A.col = 1; A.keyIdx[A.grp] = ii; } });
    }
    SDL_RenderSetClipRect(R, nullptr);
    // tip for focused key
}

static void drawEditor() {
    fillRect(PW, 0, W - PW, H, rgba(0x000000, 150));
    float x = RX - 8, y = 90, w = RW + 16, h = H - 56 - y - 14;
    fillRound(x, y, w, h, 18, UI_PANE); strokeRound(x, y, w, h, 18, 1, UI_LINE);
    const KeyDef* kd = A.findKey(A.edKey);
    F.draw(kd ? kd->label : A.edKey, x + 24, y + 20, 26, UI_INK);
    F.draw(A.edKey, x + 24, y + 54, 15, UI_MUTE);
    if (kd && kd->tip[0]) F.draw(F.fit(kd->tip, 15, w - 48), x + 24, y + 76, 15, UI_MUTE);
    Uint32 c = A.t.col(A.edKey); int a15 = A.edHasAlpha() ? A.t.alpha(PAIR.at(A.edKey)) : 15;
    float sx = x + 24, sy = y + 110, ss = 170;
    swatch(sx, sy, ss, ss, c, a15, 16);
    F.draw("#" + hex6(c), sx + ss / 2, sy + ss + 12, 24, UI_INK, 1);
    // contrast against the panel for text-ish keys
    if (A.edKey.find("text") != std::string::npos || A.edKey.find("logo") != std::string::npos || A.edKey == "clock_color" || A.edKey == "battery_color") {
        Uint32 bgc = mix(0x6A4A8A, A.t.col("bg_color"), A.t.alpha("bg_alpha") / 15.f);
        float la = lum(c), lb = lum(bgc), cr = (std::max(la, lb) + .05f) / (std::min(la, lb) + .05f);
        char b[64]; snprintf(b, sizeof b, "Contrast %.1f:1", cr);
        Col bc = cr >= 4.5f ? UI_OK : cr >= 3 ? rgba(0xFFB547) : rgba(0xFF5A5A);
        fillRound(sx, sy + ss + 52, ss, 30, 15, UI_CARD); fillCircle(sx + 18, sy + ss + 67, 5, bc);
        F.draw(b, sx + 30, sy + ss + 58, 15, UI_INK);
    }

    // sliders
    float lx = sx + ss + 36, lw = x + w - 24 - lx, rowH = 66;
    const char* names[5]; std::string vals[5];
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    if (A.edRGB) { names[0] = "Red"; names[1] = "Green"; names[2] = "Blue"; vals[0] = std::to_string(r); vals[1] = std::to_string(g); vals[2] = std::to_string(b); }
    else { names[0] = "Hue"; names[1] = "Saturation"; names[2] = "Lightness"; vals[0] = std::to_string((int)lroundf(A.eh)) + "\xC2\xB0"; vals[1] = std::to_string((int)lroundf(A.es)) + "%"; vals[2] = std::to_string((int)lroundf(A.el)) + "%"; }
    int rows = 3 + (A.edHasAlpha() ? 1 : 0);
    if (A.edHasAlpha()) { names[3] = "Opacity"; vals[3] = std::to_string((a15 * 100 + 7) / 15) + "%  (" + std::to_string(a15) + "/15)"; }
    for (int i = 0; i < rows; i++) {
        float yy = sy + i * rowH;
        bool sel = A.edRow == i;
        if (sel) fillRound(lx - 12, yy - 6, lw + 24, rowH - 6, 12, UI_CARD2);
        F.draw(names[i], lx, yy, 17, sel ? UI_INK : UI_MUTE);
        F.draw(vals[i], lx + lw, yy, 17, sel ? UI_INK : UI_MUTE, 2);
        float ty = yy + 28, th = 18, f = 0;
        // track gradient
        if (i == 3) { checker(lx, ty, lw, th, 6); hGrad(lx, ty, lw, th, rgba(c, 0), rgba(c, 255)); f = a15 / 15.f; }
        else if (A.edRGB) {
            Col a0 = rgba(i == 0 ? (Uint32)(g << 8 | b) : i == 1 ? (Uint32)(r << 16 | b) : (Uint32)(r << 16 | g << 8));
            Col a1 = rgba(i == 0 ? (Uint32)(0xFF0000 | g << 8 | b) : i == 1 ? (Uint32)(r << 16 | 0xFF00 | b) : (Uint32)(r << 16 | g << 8 | 0xFF));
            hGrad(lx, ty, lw, th, a0, a1); f = (i == 0 ? r : i == 1 ? g : b) / 255.f;
        } else if (i == 0) {
            for (int s = 0; s < 6; s++) hGrad(lx + lw * s / 6, ty, lw / 6 + 1, th, rgba(hsl2rgb(s * 60.f, 100, 50)), rgba(hsl2rgb((s + 1) * 60.f, 100, 50)));
            f = A.eh / 359.f;
        } else if (i == 1) { hGrad(lx, ty, lw, th, rgba(hsl2rgb(A.eh, 0, A.el)), rgba(hsl2rgb(A.eh, 100, A.el))); f = A.es / 100; }
        else { hGrad(lx, ty, lw / 2, th, rgba(0), rgba(hsl2rgb(A.eh, A.es, 50))); hGrad(lx + lw / 2, ty, lw / 2, th, rgba(hsl2rgb(A.eh, A.es, 50)), rgba(0xFFFFFF)); f = A.el / 100; }
        strokeRound(lx, ty, lw, th, 0, 1, rgba(0xFFFFFF, 30));
        float kx = lx + lw * clampf(f, 0, 1);
        fillCircle(kx, ty + th / 2, 13, sel ? UI_INK : rgba(0xCFD3D8)); fillCircle(kx, ty + th / 2, 8, rgba(c));
        int ri = i; hit(lx - 12, yy - 6, lw + 24, rowH - 6, [ri, lx, lw] { A.edRow = ri; A.edSetFrac(ri, (IN.tx - lx) / lw); });
    }
    // quick colours
    float qy = sy + rows * rowH + 6; bool qsel = A.edRow == rows;
    if (qsel) fillRound(lx - 12, qy - 6, lw + 24, 76, 12, UI_CARD2);
    F.draw("Quick colours", lx, qy, 17, qsel ? UI_INK : UI_MUTE);
    float qs = std::min(32.f, (lw - (NQUICK - 1) * 6) / NQUICK);
    for (int i = 0; i < NQUICK; i++) {
        float qx = lx + i * (qs + 6);
        fillRound(qx, qy + 30, qs, qs, 7, rgba(QUICK[i])); strokeRound(qx, qy + 30, qs, qs, 7, 1, rgba(0xFFFFFF, 50));
        if (qsel && A.edQuick == i) strokeRound(qx - 4, qy + 26, qs + 8, qs + 8, 9, 2.5f, UI_ACC);
        int qi = i; hit(qx, qy + 26, qs, qs + 8, [qi] { A.edRow = A.edRows() - 1; A.edQuick = qi; A.edSetRGB(QUICK[qi] >> 16 & 255, QUICK[qi] >> 8 & 255, QUICK[qi] & 255); rgb2hsl(QUICK[qi], A.eh, A.es, A.el); });
    }
    // buttons
    float by = y + h - 64;
    fillRound(x + w - 24 - 150, by, 150, 44, 22, UI_ACC); F.draw("Done", x + w - 24 - 75, by + 11, 19, rgba(0xFFFFFF), 1);
    hit(x + w - 24 - 150, by, 150, 44, [] { A.closeEditor(true); });
    fillRound(x + w - 24 - 300, by, 136, 44, 22, UI_CARD2); F.draw("Cancel", x + w - 24 - 232, by + 11, 19, UI_INK, 1);
    hit(x + w - 24 - 300, by, 136, 44, [] { A.closeEditor(false); });
    fillRound(sx, by, 150, 44, 22, UI_CARD2); F.draw(A.edRGB ? "Use HSL" : "Use RGB", sx + 75, by + 11, 19, UI_INK, 1);
    hit(sx, by, 150, 44, [] { A.edRGB = !A.edRGB; });
}

static void miniPreview(float x, float y, float w, float h, const Theme& T) {
    vGrad(x, y, w, h, rgba(0xFF9A6B), rgba(0x24305E));
    fillRect(x, y, w, h, T.ca("bg_color"));
    F.draw("Ultra", x + 8, y + 6, 15, T.c("logo_color_1"));
    F.draw("hand", x + 8 + F.width("Ultra", 15), y + 6, 15, T.c("logo_color_2"));
    float yy = y + 30;
    for (int i = 0; i < 4; i++) {
        if (i == 1) { fillRect(x + 4, yy - 2, w - 8, 14, T.ca("selection_bg_color")); strokeRound(x + 4, yy - 2, w - 8, 14, 1, 1.5f, T.c("highlight_color_1")); }
        fillRound(x + 8, yy + 2, (w - 30) * (i == 1 ? .55f : .7f - i * .08f), 6, 3, T.c(i == 1 ? "selection_text_color" : "text_color"));
        fillRound(x + w - 22, yy + 2, 12, 6, 3, T.c(i == 2 ? "on_text_color" : "overlay_version_text_color"));
        yy += 17;
    }
}

static void drawPresets() {
    float y0 = 140; int cols = 2; float gap = 12, cw = (RW - gap) / cols, ch = 112;
    int n = NPALS + 1;
    float target = std::max(0.f, (A.presetIdx / cols) * (ch + gap) - 200);
    static float scroll = 0; scroll += (target - scroll) * .3f;
    SDL_Rect clip = {(int)RX - 4, (int)y0, (int)RW + 8, (int)(H - 56 - y0 - 8)}; SDL_RenderSetClipRect(R, &clip);
    for (int i = 0; i < n; i++) {
        float x = RX + (i % cols) * (cw + gap), y = y0 + (i / cols) * (ch + gap) - scroll;
        bool sel = A.presetIdx == i;
        Theme T = i == 0 ? defaultTheme() : themeFromPal(PALS[i - 1]);
        fillRound(x, y, cw, ch, 14, sel ? UI_CARD2 : UI_CARD);
        if (sel) strokeRound(x, y, cw, ch, 14, 2.5f, UI_ACC);
        miniPreview(x + 10, y + 10, 104, ch - 20, T);
        F.draw(i == 0 ? "Ultrahand default" : PALS[i - 1].name, x + 128, y + 14, 20, UI_INK);
        F.draw(F.fit(i == 0 ? "The colours Ultrahand ships with." : PALS[i - 1].desc, 15, cw - 140), x + 128, y + 42, 15, UI_MUTE);
        const char* sk[] = {"bg_color", "highlight_color_1", "highlight_color_2", "on_text_color", "text_color"};
        for (int s = 0; s < 5; s++) fillRect(x + 128 + s * 34, y + ch - 28, 34, 12, T.c(sk[s]));
        int ii = i; hit(x, y, cw, ch, [ii] { if (A.presetIdx == ii) { Theme b = A.t; std::string nm = A.t.name; A.t = ii == 0 ? defaultTheme() : themeFromPal(PALS[ii - 1]); A.t.name = nm; A.commit(b, "Preset applied"); A.say("Preset applied. Press - to undo."); } else A.presetIdx = ii; });
    }
    SDL_RenderSetClipRect(R, nullptr);
}

struct TRow { std::string label, sub; std::function<void()> a, x, y; bool file; };
static std::vector<TRow> themeRows() {
    std::vector<TRow> r;
    r.push_back({"Apply to Ultrahand", "Save as " + A.t.name + ".ini and make it the active theme", [] { A.saveTheme(true); }, nullptr, nullptr, false});
    r.push_back({"Save", "Save to /config/ultrahand/themes/" + A.t.name + ".ini", [] { A.saveTheme(false); }, nullptr, nullptr, false});
    r.push_back({"Rename", "Change the theme's file name", [] { std::string s; if (keyboard("Theme name", A.t.name, s)) { Theme b = A.t; A.t.name = safeName(s); A.commit(b, "Renamed"); A.say("Renamed to " + A.t.name); } }, nullptr, nullptr, false});
    r.push_back({"Save as a copy", "Keep the original and save this under a new name", [] { std::string s; if (keyboard("Name for the copy", A.t.name + "_copy", s)) { Theme b = A.t; A.t.name = safeName(s); A.commit(b, "Copied"); A.saveTheme(false); } }, nullptr, nullptr, false});
    r.push_back({"Load the active theme", "Open the theme Ultrahand is using right now", [] {
        std::string txt; Theme n; n.name = A.t.name;
        if (readFile(ACTIVE_THEME, txt) && parseTheme(txt, n)) { Theme b = A.t; A.t = n; A.commit(b, "Loaded active theme"); A.say("Loaded the active theme."); }
        else A.say("Ultrahand is using its built-in default (no theme.ini).");
    }, nullptr, nullptr, false});
    r.push_back({"Start over", "Reset every colour to Ultrahand's default", [] { A.confirm("Start over?", "Every colour goes back to Ultrahand's default. You can undo this.", [] { Theme b = A.t; std::string nm = A.t.name; A.t = defaultTheme(); A.t.name = nm; A.commit(b, "Start over"); }); }, nullptr, nullptr, false});
    for (auto& f : A.files) {
        std::string name = f;
        r.push_back({f + ".ini", "A open   Y apply   X delete",
            [name] { if (A.dirty()) A.confirm("Open " + name + "?", "Unsaved changes stay in Undo (-) if you need them.", [name] { A.loadFile(name); }); else A.loadFile(name); },
            [name] { A.confirm("Delete " + name + ".ini?", "This removes the file from your SD card.", [name] { remove((THEMES_DIR + name + ".ini").c_str()); A.scanFiles(); A.themeRow = 0; A.say("Deleted " + name + ".ini"); }); },
            [name] { std::string txt; if (readFile(THEMES_DIR + name + ".ini", txt) && writeFile(ACTIVE_THEME, txt)) A.say("Applied " + name + ". Reopen Ultrahand, or restart, to see it."); else A.say("Couldn't apply " + name + "."); },
            true});
    }
    return r;
}

static void drawThemes() {
    auto rows = themeRows();
    A.themeRow = clampi(A.themeRow, 0, (int)rows.size() - 1);
    float y0 = 140, rowH = 64, gh = H - 56 - y0 - 8;
    float tgt = clampf(A.themeRow * rowH - gh / 2 + rowH, 0, std::max(0.f, rows.size() * rowH + 40 - gh));
    A.themeScroll += (tgt - A.themeScroll) * .3f;
    SDL_Rect clip = {(int)RX - 4, (int)y0, (int)RW + 8, (int)gh}; SDL_RenderSetClipRect(R, &clip);
    float y = y0 - A.themeScroll;
    for (size_t i = 0; i < rows.size(); i++) {
        if (rows[i].file && (i == 0 || !rows[i - 1].file)) { F.draw("Your themes on the SD card", RX + 4, y + 8, 16, UI_MUTE); y += 40; }
        bool sel = (int)i == A.themeRow;
        fillRound(RX, y, RW, rowH - 8, 12, sel ? UI_CARD2 : UI_CARD);
        if (sel) strokeRound(RX, y, RW, rowH - 8, 12, 2.5f, UI_ACC);
        F.draw(rows[i].label, RX + 18, y + 7, 19, i == 0 ? rgba(0xFFC2B8) : UI_INK);
        F.draw(F.fit(rows[i].sub, 15, RW - 40), RX + 18, y + 32, 15, UI_MUTE);
        if (rows[i].file && rows[i].label == A.t.name + ".ini") F.draw("open now", RX + RW - 18, y + 18, 15, UI_OK, 2);
        int ii = (int)i; hit(RX, y, RW, rowH - 8, [ii] { auto rr = themeRows(); if (A.themeRow == ii) { if (rr[ii].a) rr[ii].a(); } else A.themeRow = ii; });
        y += rowH;
    }
    if (A.files.empty()) { F.draw("No saved themes yet. Save one and it shows up here.", RX + 4, y + 10, 16, UI_MUTE); y += 40; }
    F.draw(std::string("Ultrahand Theme Studio v") + APP_VERSION_STR + "  \xC2\xB7  Made by Claude Pro and Zain Abbar", RX + 4, y + 16, 15, UI_MUTE);
    F.draw("Fan-made. Not affiliated with the developers of Ultrahand Overlay.", RX + 4, y + 40, 15, UI_MUTE);
    SDL_RenderSetClipRect(R, nullptr);
}

static void drawConfirm() {
    fillRect(0, 0, W, H, rgba(0, 170));
    float w = 560, h = 220, x = (W - w) / 2, y = (H - h) / 2;
    fillRound(x, y, w, h, 18, UI_PANE); strokeRound(x, y, w, h, 18, 1, UI_LINE);
    F.draw(A.cfTitle, x + 28, y + 26, 24, UI_INK);
    F.draw(F.fit(A.cfText, 17, w - 56), x + 28, y + 70, 17, UI_MUTE);
    fillRound(x + w - 28 - 160, y + h - 70, 160, 46, 23, UI_ACC); F.draw("Yes", x + w - 28 - 80, y + h - 58, 19, rgba(0xFFFFFF), 1);
    fillRound(x + w - 28 - 320, y + h - 70, 146, 46, 23, UI_CARD2); F.draw("Cancel", x + w - 28 - 247, y + h - 58, 19, UI_INK, 1);
    hit(x + w - 28 - 160, y + h - 70, 160, 46, [] { A.cfOpen = false; if (A.cfYes) A.cfYes(); });
    hit(x + w - 28 - 320, y + h - 70, 146, 46, [] { A.cfOpen = false; });
}

// ---------------------------------------------------------------- logic per frame
static void update() {
    if (A.cfOpen) {
        if (IN.a) { A.cfOpen = false; if (A.cfYes) A.cfYes(); }
        else if (IN.b) A.cfOpen = false;
        return;
    }
    if (A.edOpen) {
        int rows = A.edRows();
        if (IN.up) A.edRow = (A.edRow + rows - 1) % rows;
        if (IN.down) A.edRow = (A.edRow + 1) % rows;
        bool isQuick = A.edRow == rows - 1;
        float step = (IN.holdZL || IN.holdZR) ? 10.f : 1.f;
        if (IN.left || IN.right) {
            int dir = IN.right ? 1 : -1;
            if (isQuick) { A.edQuick = (A.edQuick + dir + NQUICK) % NQUICK; }
            else A.edAdjust(A.edRow, dir * step * (A.edRow == 0 && !A.edRGB ? 2.f : 1.f));
        }
        if (isQuick && IN.y) { Uint32 q = QUICK[A.edQuick]; A.edSetRGB(q >> 16 & 255, q >> 8 & 255, q & 255); rgb2hsl(q, A.eh, A.es, A.el); }
        else if (IN.y) A.edRGB = !A.edRGB;
        if (IN.x) { const KeyDef* kd = A.findKey(A.edKey); if (kd) { A.t.v[A.edKey] = kd->def; if (A.edHasAlpha()) { for (int i = 0; i < NALPHAS; i++) if (PAIR.at(A.edKey) == ALPHAS[i].key) A.t.v[ALPHAS[i].key] = ALPHAS[i].def; } rgb2hsl(A.t.col(A.edKey), A.eh, A.es, A.el); A.say("Back to Ultrahand's default for this one."); } }
        if (IN.a) { if (isQuick) { Uint32 q = QUICK[A.edQuick]; A.edSetRGB(q >> 16 & 255, q >> 8 & 255, q & 255); rgb2hsl(q, A.eh, A.es, A.el); } else A.closeEditor(true); }
        if (IN.b) A.closeEditor(false);
        if (IN.plus) A.closeEditor(true);
        return;
    }
    if (IN.l) A.tab = (A.tab + TAB_N - 1) % TAB_N;
    if (IN.r) A.tab = (A.tab + 1) % TAB_N;
    if (IN.minus) A.doUndo();
    if (IN.zr) A.doRedo();
    if (IN.zl) A.doUndo();
    if (IN.plus) {
        if (A.dirty()) A.confirm("Leave without saving?", "Your changes are kept as a draft and come back next time.", [] { A.quit = true; });
        else A.quit = true;
        return;
    }
    if (A.tab == TAB_COLOURS) {
        auto ks = A.groupKeys(A.grp);
        if (A.col == 0) {
            if (IN.up) A.grp = (A.grp + NGROUPS - 1) % NGROUPS;
            if (IN.down) A.grp = (A.grp + 1) % NGROUPS;
            if (IN.right || IN.a) A.col = 1;
        } else {
            int& k = A.keyIdx[A.grp];
            if (IN.up) { if (k > 0) k--; else { A.grp = (A.grp + NGROUPS - 1) % NGROUPS; A.keyIdx[A.grp] = (int)A.groupKeys(A.grp).size() - 1; } }
            if (IN.down) { if (k < (int)ks.size() - 1) k++; else { A.grp = (A.grp + 1) % NGROUPS; A.keyIdx[A.grp] = 0; } }
            if (IN.left || IN.b) A.col = 0;
            if (IN.a) if (const KeyDef* kd = A.curKey()) A.openEditor(kd->key);
            if (IN.x) if (const KeyDef* kd = A.curKey()) {
                Theme b = A.t; A.t.v[kd->key] = kd->def;
                auto pr = PAIR.find(kd->key); if (pr != PAIR.end()) for (int i = 0; i < NALPHAS; i++) if (pr->second == ALPHAS[i].key) A.t.v[ALPHAS[i].key] = ALPHAS[i].def;
                A.commit(b, std::string(kd->label) + " reset"); A.say(std::string(kd->label) + " reset to default.");
            }
        }
        if (IN.y) A.saveTheme(true);
    } else if (A.tab == TAB_PRESETS) {
        int n = NPALS + 1;
        if (IN.left) A.presetIdx = (A.presetIdx + n - 1) % n;
        if (IN.right) A.presetIdx = (A.presetIdx + 1) % n;
        if (IN.up) A.presetIdx = std::max(0, A.presetIdx - 2);
        if (IN.down) A.presetIdx = std::min(n - 1, A.presetIdx + 2);
        if (IN.a) { Theme b = A.t; std::string nm = A.t.name; A.t = A.presetIdx == 0 ? defaultTheme() : themeFromPal(PALS[A.presetIdx - 1]); A.t.name = nm; A.commit(b, "Preset applied"); A.say("Preset applied. Press - to undo."); }
        if (IN.y) A.saveTheme(true);
    } else {
        auto rows = themeRows(); int n = (int)rows.size();
        if (IN.up) A.themeRow = (A.themeRow + n - 1) % n;
        if (IN.down) A.themeRow = (A.themeRow + 1) % n;
        if (A.themeRow < n) {
            if (IN.a && rows[A.themeRow].a) rows[A.themeRow].a();
            else if (IN.x && rows[A.themeRow].x) rows[A.themeRow].x();
            else if (IN.y && rows[A.themeRow].y) rows[A.themeRow].y();
        }
    }
}

static void render() {
    A.hits.clear(); A.marks.clear();
    SDL_SetRenderDrawColor(R, 16, 17, 20, 255); SDL_RenderClear(R);
    drawPreview();
    fillRect(PW, 0, W - PW, H, UI_BG);
    drawTopBar();
    if (A.tab == TAB_COLOURS) drawColours();
    else if (A.tab == TAB_PRESETS) drawPresets();
    else drawThemes();

    std::vector<std::pair<std::string, std::string>> hints;
    if (A.edOpen) hints = {{"\xE2\x86\x91\xE2\x86\x93", "Choose"}, {"\xE2\x86\x90\xE2\x86\x92", "Adjust"}, {"ZL/ZR", "x10"}, {"X", "Default"}, {"Y", A.edRow == A.edRows() - 1 ? "Use colour" : "RGB/HSL"}, {"B", "Cancel"}, {"A", "Done"}};
    else if (A.tab == TAB_COLOURS) hints = {{"-", "Undo"}, {"ZR", "Redo"}, {"X", "Default"}, {"Y", "Apply"}, {"A", "Edit"}, {"+", "Exit"}};
    else if (A.tab == TAB_PRESETS) hints = {{"-", "Undo"}, {"Y", "Apply"}, {"A", "Use preset"}, {"+", "Exit"}};
    else hints = {{"-", "Undo"}, {"A", "Select"}, {"+", "Exit"}};

    // focus outline on the preview
    std::string fk;
    if (A.edOpen) fk = A.edKey;
    else if (A.tab == TAB_COLOURS && A.col == 1 && A.curKey()) fk = A.curKey()->key;
    if (!fk.empty()) drawFocusMarks(fk);
    // tapping the preview jumps to that colour
    {
        std::vector<Mark> ms = A.marks;
        hit(0, 0, PW, H, [ms] {
            const Mark* best = nullptr;
            for (auto& m : ms) if (IN.tx >= m.r.x && IN.tx <= m.r.x + m.r.w && IN.ty >= m.r.y && IN.ty <= m.r.y + m.r.h)
                if (!best || m.r.w * m.r.h < best->r.w * best->r.h) best = &m;
            if (best && !A.edOpen) { A.focusKey(best->key); A.say("Editing " + std::string(A.findKey(best->key) ? A.findKey(best->key)->label : best->key.c_str())); }
        });
        // preview hit must be checked last (it is the largest); move to front so later hits win
        std::rotate(A.hits.begin(), A.hits.end() - 1, A.hits.end());
    }
    if (A.edOpen) { A.hits.clear(); drawEditor(); }
    drawFooter(hints);
    if (A.cfOpen) { A.hits.clear(); drawConfirm(); }
}

static void handleTouch() {
    if (IN.tap) {
        for (int i = (int)A.hits.size() - 1; i >= 0; i--) {
            const Hit& h = A.hits[i];
            if (IN.tx >= h.r.x && IN.tx <= h.r.x + h.r.w && IN.ty >= h.r.y && IN.ty <= h.r.y + h.r.h) { auto fn = h.fn; fn(); break; }
        }
    }
    if (IN.drag && A.edOpen && IN.touching && A.edRow < A.edRows() - 1) {
        // drag the focused slider
        float x = RX - 8, w = RW + 16, sx = x + 24, ss = 170, lx = sx + ss + 36, lw = x + w - 24 - lx;
        A.edSetFrac(A.edRow, (IN.dx - lx) / lw);
    }
}

// ---------------------------------------------------------------- main
int main(int argc, char** argv) {
    const char* shot = nullptr; int frames = -1;
#ifndef __SWITCH__
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--shot") && i + 1 < argc) shot = argv[++i];
        else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--keys") && i + 1 < argc) {
            std::string s = argv[++i]; size_t p = 0;
            while (p < s.size()) { size_t e = s.find(' ', p); if (e == std::string::npos) e = s.size(); if (e > p) scriptKeys.push_back(s.substr(p, e - p)); scriptKeys.push_back("."); p = e + 1; }
        }
    }
#else
    (void)argc; (void)argv; (void)shot; (void)frames; (void)scriptPos;
#endif

#ifdef __SWITCH__
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&pad);
    plInitialize(PlServiceType_User);
#endif
    if (SDL_Init(SDL_INIT_VIDEO) < 0) { printf("SDL_Init: %s\n", SDL_GetError()); return 1; }
    SDL_Window* win = SDL_CreateWindow("Ultrahand Theme Studio", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, 0);
    R = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!R) R = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    SDL_SetRenderDrawBlendMode(R, SDL_BLENDMODE_BLEND);

    // font
#ifdef __SWITCH__
    PlFontData font;
    if (R_FAILED(plGetSharedFontByType(&font, PlSharedFontType_Standard)) || !F.load((const unsigned char*)font.address, font.size)) { SDL_Quit(); return 1; }
#else
    {
        const char* paths[] = {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "C:/Windows/Fonts/segoeui.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf"};
        static std::string data;
        for (auto p : paths) if (readFile(p, data)) break;
        if (data.empty() || !F.load((const unsigned char*)data.data(), data.size())) { printf("No font found\n"); return 1; }
    }
#endif

    A.start();
    int frame = 0;
#ifdef __SWITCH__
    while (appletMainLoop() && !A.quit) {
#else
    while (!A.quit) {
#endif
        pollInput(A.quit);
        update();
        render();
        handleTouch();
        SDL_RenderPresent(R);
        frame++;
#ifndef __SWITCH__
        if (shot && frames >= 0 && frame >= frames) {
            render();
            SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
            SDL_RenderReadPixels(R, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch);
            SDL_SaveBMP(s, shot); SDL_FreeSurface(s);
            break;
        }
#endif
    }
    for (auto& a : F.atlases) SDL_DestroyTexture(a.tex);
    SDL_DestroyRenderer(R); SDL_DestroyWindow(win);
    SDL_Quit();
#ifdef __SWITCH__
    plExit();
#endif
    return 0;
}
