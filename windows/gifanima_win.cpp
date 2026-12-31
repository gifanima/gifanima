// gifanima 2.3.0 — Native Windows Edition (Win32 + GDI + GDI+ decode + WinHTTP)
// Single self-contained executable: ultra-low RAM/CPU, Win+D safe, true Desktop vs Overlay mode,
// dark-themed search & controls, 6 online anime GIF sources with smart autocomplete search.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>
#include <shlwapi.h>
#include <winhttp.h>
#include <dwmapi.h>
#include <objbase.h>
#include <gdiplus.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

#include "resource.h"
#include "../src/i18n.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

static const char *APP_VERSION_STR = "2.10.3";
static const wchar_t *APP_VERSION_W = L"2.10.3";
static const char *APP_RELEASES_API = "https://api.github.com/repos/gifanima/gifanima/releases/latest";

using namespace Gdiplus;

enum AppTheme {
    THEME_DARK   = 0,
    THEME_SYSTEM = 1,
    THEME_LIGHT  = 2
};

// ---- Dynamic Material Design 3 (Sakura Pink) Palette — Dark & Light ----
static COLORREF CLR_BG         = RGB(11, 13, 19);    // #0b0d13
static COLORREF CLR_SIDEBAR    = RGB(13, 15, 22);
static COLORREF CLR_CARD       = RGB(20, 23, 34);
static COLORREF CLR_CARD_HOV   = RGB(28, 32, 47);
static COLORREF CLR_INPUT      = RGB(20, 23, 34);
static COLORREF CLR_WELL       = RGB(12, 14, 21);
static COLORREF CLR_WELL_CHK   = RGB(20, 24, 35);
static COLORREF CLR_BORDER     = RGB(44, 50, 68);
static COLORREF CLR_DIVIDER    = RGB(32, 36, 50);
static COLORREF CLR_BTN_DARK   = RGB(34, 38, 54);
static COLORREF CLR_PILL_BG    = RGB(26, 30, 44);
static COLORREF CLR_TRACK_BG   = RGB(52, 58, 78);
static COLORREF CLR_TEXT       = RGB(242, 238, 241);
static COLORREF CLR_TEXT_DARK  = RGB(31, 6, 20);
static COLORREF CLR_MUTED      = RGB(162, 158, 174);
static COLORREF CLR_ACCENT     = RGB(232, 93, 159);  // #e85d9f
static COLORREF CLR_ACCENT_HI  = RGB(255, 140, 194); // #ff8cc2
static COLORREF CLR_ACCENT_DIM = RGB(58, 28, 46);
static COLORREF CLR_PINK       = RGB(255, 140, 194);
static COLORREF CLR_PINK_DIM   = RGB(58, 28, 46);
static COLORREF CLR_WARN       = RGB(246, 173, 85);
static COLORREF CLR_WARN_DIM   = RGB(72, 50, 24);

static bool g_is_light = false;

static void apply_palette_for_theme(bool light) {
    g_is_light = light;
    if (light) {
        CLR_BG         = RGB(255, 246, 250); // #fff6fa
        CLR_SIDEBAR    = RGB(255, 242, 248);
        CLR_CARD       = RGB(255, 255, 255);
        CLR_CARD_HOV   = RGB(255, 248, 252);
        CLR_INPUT      = RGB(255, 255, 255);
        CLR_WELL       = RGB(252, 240, 246);
        CLR_WELL_CHK   = RGB(244, 224, 234);
        CLR_BORDER     = RGB(228, 208, 218);
        CLR_DIVIDER    = RGB(232, 214, 224);
        CLR_BTN_DARK   = RGB(242, 229, 236);
        CLR_PILL_BG    = RGB(252, 241, 247);
        CLR_TRACK_BG   = RGB(222, 202, 214);
        CLR_TEXT       = RGB(33, 24, 29);    // #21181d
        CLR_TEXT_DARK  = RGB(255, 255, 255);
        CLR_MUTED      = RGB(112, 92, 104);
        CLR_ACCENT     = RGB(194, 46, 119);  // #c22e77
        CLR_ACCENT_HI  = RGB(229, 89, 154);  // #e5599a
        CLR_ACCENT_DIM = RGB(248, 218, 233);
        CLR_PINK       = RGB(184, 41, 111);  // #b8296f
        CLR_PINK_DIM   = RGB(248, 218, 233);
        CLR_WARN       = RGB(180, 83, 9);
        CLR_WARN_DIM   = RGB(254, 235, 205);
    } else {
        CLR_BG         = RGB(11, 13, 19);
        CLR_SIDEBAR    = RGB(13, 15, 22);
        CLR_CARD       = RGB(20, 23, 34);
        CLR_CARD_HOV   = RGB(28, 32, 47);
        CLR_INPUT      = RGB(20, 23, 34);
        CLR_WELL       = RGB(12, 14, 21);
        CLR_WELL_CHK   = RGB(20, 24, 35);
        CLR_BORDER     = RGB(44, 50, 68);
        CLR_DIVIDER    = RGB(32, 36, 50);
        CLR_BTN_DARK   = RGB(34, 38, 54);
        CLR_PILL_BG    = RGB(26, 30, 44);
        CLR_TRACK_BG   = RGB(52, 58, 78);
        CLR_TEXT       = RGB(242, 238, 241);
        CLR_TEXT_DARK  = RGB(31, 6, 20);
        CLR_MUTED      = RGB(162, 158, 174);
        CLR_ACCENT     = RGB(232, 93, 159);
        CLR_ACCENT_HI  = RGB(255, 140, 194);
        CLR_ACCENT_DIM = RGB(58, 28, 46);
        CLR_PINK       = RGB(255, 140, 194);
        CLR_PINK_DIM   = RGB(58, 28, 46);
        CLR_WARN       = RGB(246, 173, 85);
        CLR_WARN_DIM   = RGB(72, 50, 24);
    }
}

static bool detect_win_system_light() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) return false;
    DWORD val = 0, sz = sizeof(val), type = 0;
    LONG r = RegQueryValueExW(hKey, L"AppsUseLightTheme", nullptr, &type, (BYTE *)&val, &sz);
    RegCloseKey(hKey);
    return (r == ERROR_SUCCESS && type == REG_DWORD && val == 1);
}

// ---- Custom Messages ----
static const UINT WM_TRAYICON          = WM_APP + 1;
static const UINT WM_APP_SHOW_LAUNCHER = WM_APP + 2;
static const UINT WM_APP_ONLINE_DONE   = WM_APP + 3;
static const UINT WM_APP_PREVIEW_DONE  = WM_APP + 4;
static const UINT WM_APP_DL_DONE       = WM_APP + 5;
static const UINT WM_APP_LIB_DONE      = WM_APP + 6;
static const UINT WM_APP_ACTIVE_THUMB  = WM_APP + 7;
static const UINT WM_APP_FOREGROUND    = WM_APP + 8;
static const UINT WM_APP_UPDATE_RESULT = WM_APP + 9;
static const UINT WM_APP_UPDATE_DL     = WM_APP + 10;

static const UINT_PTR TIMER_SAVE      = 9001;
static const UINT_PTR TIMER_ANIM_GRID = 9002;
static const UINT_PTR TIMER_TOAST     = 9003;
static const UINT_PTR TIMER_ZORDER    = 9004;
static const UINT_PTR TIMER_UI_ANIM   = 9005;
static const UINT_PTR TIMER_CTX_ANIM  = 9006;
static const UINT_PTR TIMER_OV_ANIM   = 2;

enum OverlayAnimMode {
    OV_ANIM_NONE = 0,
    OV_ANIM_SPAWN,
    OV_ANIM_DESPAWN,
    OV_ANIM_REPLACE_IN
};

static const wchar_t *CLS_OVERLAY  = L"gifanima_overlay_wnd";
static const wchar_t *CLS_LAUNCHER = L"gifanima_launcher_wnd";
static const wchar_t *CLS_SLIDER   = L"gifanima_slider_popup";
static const wchar_t *CLS_CTXMENU  = L"gifanima_ctx_menu";

// ---- Resource Limits ----
static const int THUMB_MAX_W      = 128;
static const int THUMB_MAX_H      = 104;
static const int THUMB_MAX_FRAMES = 12;
static const int MASCOT_SIZE      = 160;
static const int MASCOT_MAX_FRM   = 16;
static const int PREVIEW_WORKERS  = 3;

static UINT WM_TASKBAR_CREATED = 0;

// ---- UTF-8 / UTF-16 helpers ----
static std::wstring utf8_to_wide(const std::string &s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

static std::string wide_to_utf8(const std::wstring &w) {
    if (w.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

static std::string trim_str(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static std::string lower_ascii(std::string s) {
    for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
    return s;
}

static std::string url_encode_tag(const std::string &raw) {
    std::string t = lower_ascii(trim_str(raw));
    std::string out;
    for (unsigned char c : t) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == '(' || c == ')')
            out.push_back((char)c);
        else if (c == ' ')
            out.push_back('_');
        else if (c == '+')
            out.push_back('+');
        else {
            char buf[8];
            snprintf(buf, sizeof(buf), "%%%02X", c);
            out += buf;
        }
    }
    return out;
}

static std::wstring basename_w(const std::wstring &path) {
    size_t p = path.find_last_of(L"\\/");
    return p == std::wstring::npos ? path : path.substr(p + 1);
}

static std::wstring pretty_name_from_path(const std::wstring &path) {
    std::wstring b = basename_w(path);
    size_t dot = b.find_last_of(L'.');
    if (dot != std::wstring::npos && dot > 0) b = b.substr(0, dot);
    for (wchar_t &c : b) if (c == L'_' || c == L'-') c = L' ';
    return b;
}

static std::wstring sanitize_filename_w(const std::wstring &name) {
    std::wstring out;
    for (wchar_t c : name) {
        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
            (c >= L'0' && c <= L'9') || c == L'.' || c == L'-' || c == L'_')
            out.push_back(c);
        else if (c == L' ') out.push_back(L'_');
    }
    if (out.empty()) out = L"anima.gif";
    return out;
}

static bool file_exists_w(const std::wstring &p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void mkdir_p_w(const std::wstring &path) {
    SHCreateDirectoryExW(nullptr, path.c_str(), nullptr);
}

static std::string sha1_like_hex(const std::string &s) {
    uint64_t h1 = 14695981039346656037ULL;
    uint64_t h2 = 1099511628211ULL ^ 0x9e3779b97f4a7c15ULL;
    for (unsigned char c : s) {
        h1 ^= c; h1 *= 1099511628211ULL;
        h2 ^= (c + 0x55); h2 *= 14029467366897019727ULL;
    }
    char buf[40];
    snprintf(buf, sizeof(buf), "%016llx%016llx", (unsigned long long)h1, (unsigned long long)h2);
    return buf;
}

static bool is_gif_magic(const uint8_t *data, size_t len) {
    return len >= 6 && (memcmp(data, "GIF87a", 6) == 0 || memcmp(data, "GIF89a", 6) == 0);
}

static bool is_gif_path(const std::wstring &path) {
    if (path.size() < 4) return false;
    std::wstring ext = path.substr(path.size() - 4);
    for (wchar_t &c : ext) if (c >= L'A' && c <= L'Z') c = (wchar_t)(c - L'A' + L'a');
    return ext == L".gif";
}

static bool is_animated_gif_file(const std::wstring &path) {
    if (!is_gif_path(path) || !file_exists_w(path)) return false;
    FILE *fp = _wfopen(path.c_str(), L"rb");
    if (!fp) return false;
    uint8_t sig[6]{};
    size_t r = fread(sig, 1, 6, fp);
    fclose(fp);
    if (!is_gif_magic(sig, r)) return false;
    auto img = std::unique_ptr<Image>(Image::FromFile(path.c_str(), FALSE));
    if (!img || img->GetLastStatus() != Ok) return false;
    UINT dimCount = img->GetFrameDimensionsCount();
    if (dimCount == 0) return false;
    std::vector<GUID> dims(dimCount);
    img->GetFrameDimensionsList(dims.data(), dimCount);
    UINT frames = img->GetFrameCount(&dims[0]);
    return frames > 1;
}

// ---- Minimal JSON helpers ----
static std::string json_escape(const std::string &s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c >= 0x20) o.push_back((char)c);
    }
    o.push_back('"');
    return o;
}

static bool json_extract_str(const std::string &obj, const std::string &key, std::string &out) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return false;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return false;
    p++;
    while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t' || obj[p] == '\r' || obj[p] == '\n')) p++;
    if (p >= obj.size() || obj[p] != '"') return false;
    p++;
    std::string res;
    while (p < obj.size() && obj[p] != '"') {
        if (obj[p] == '\\' && p + 1 < obj.size()) {
            char nc = obj[p + 1];
            if (nc == 'n') res.push_back('\n');
            else if (nc == 't') res.push_back('\t');
            else if (nc == '/') res.push_back('/');
            else if (nc == 'u' && p + 5 < obj.size()) {
                unsigned int cp = 0;
                if (sscanf(obj.c_str() + p + 2, "%4x", &cp) == 1 && cp > 0) {
                    if (cp < 0x80) {
                        res.push_back((char)cp);
                    } else if (cp < 0x800) {
                        res.push_back((char)(0xC0 | (cp >> 6)));
                        res.push_back((char)(0x80 | (cp & 0x3F)));
                    } else {
                        res.push_back((char)(0xE0 | (cp >> 12)));
                        res.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
                        res.push_back((char)(0x80 | (cp & 0x3F)));
                    }
                }
                p += 4;
            } else res.push_back(nc);
            p += 2;
        } else {
            res.push_back(obj[p++]);
        }
    }
    out = res;
    return true;
}

static bool json_extract_bool(const std::string &obj, const std::string &key, bool def) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return def;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return def;
    p++;
    while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t')) p++;
    if (obj.compare(p, 4, "true") == 0) return true;
    if (obj.compare(p, 5, "false") == 0) return false;
    return def;
}

static double json_extract_num(const std::string &obj, const std::string &key, double def) {
    std::string pat = "\"" + key + "\"";
    size_t p = obj.find(pat);
    if (p == std::string::npos) return def;
    p = obj.find(':', p + pat.size());
    if (p == std::string::npos) return def;
    p++;
    while (p < obj.size() && (obj[p] == ' ' || obj[p] == '\t')) p++;
    char *end = nullptr;
    double v = strtod(obj.c_str() + p, &end);
    if (end == obj.c_str() + p || !std::isfinite(v)) return def;
    return v;
}

static std::vector<std::string> json_split_objects(const std::string &json, size_t start = 0) {
    std::vector<std::string> out;
    int depth = 0;
    bool in_str = false, esc = false;
    size_t obj_start = std::string::npos;
    for (size_t i = start; i < json.size(); i++) {
        char c = json[i];
        if (in_str) {
            if (esc) esc = false;
            else if (c == '\\') esc = true;
            else if (c == '"') in_str = false;
            continue;
        }
        if (c == '"') { in_str = true; continue; }
        if (c == '{') {
            if (depth == 0) obj_start = i;
            depth++;
        } else if (c == '}') {
            depth--;
            if (depth == 0 && obj_start != std::string::npos) {
                out.push_back(json.substr(obj_start, i - obj_start + 1));
                obj_start = std::string::npos;
            }
        }
    }
    return out;
}

// ---- WinHTTP GET helper (handles query strings, redirects, strict timeout) ----
// ---- Reusable WinHTTP Session (saves TLS handshakes & handle churn!) ----
static std::mutex g_http_mtx;
static HINTERNET g_http_sess = nullptr;

static HINTERNET get_http_session() {
    std::lock_guard<std::mutex> lk(g_http_mtx);
    if (!g_http_sess) {
        g_http_sess = WinHttpOpen(L"gifanima/2.7.0 (Windows)", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (g_http_sess) {
            WinHttpSetTimeouts(g_http_sess, 6000, 8000, 10000, 12000);
        }
    }
    return g_http_sess;
}

static void close_http_session() {
    std::lock_guard<std::mutex> lk(g_http_mtx);
    if (g_http_sess) {
        WinHttpCloseHandle(g_http_sess);
        g_http_sess = nullptr;
    }
}

static bool http_get_bytes(const std::string &url_utf8, std::vector<uint8_t> &out, size_t max_bytes = 10 * 1024 * 1024) {
    out.clear();
    std::wstring wurl = utf8_to_wide(url_utf8);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256]{}, path[2048]{}, extra[2048]{};
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path; uc.dwUrlPathLength = 2048;
    uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2048;
    if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) return false;

    std::wstring full_path = std::wstring(path) + std::wstring(extra);
    if (full_path.empty()) full_path = L"/";

    HINTERNET hSess = get_http_session();
    if (!hSess) return false;

    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort, 0);
    if (!hConn) return false;

    DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(hConn, L"GET", full_path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                        WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) { WinHttpCloseHandle(hConn); return false; }

#ifdef WINHTTP_OPTION_REDIRECT_POLICY
    DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
    WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
#endif

    bool ok = false;
    if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hReq, nullptr)) {
        DWORD status = 0, sz = sizeof(status);
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX);
        if (status >= 200 && status < 300) {
            uint8_t buf[16384];
            DWORD read = 0;
            ok = true;
            while (WinHttpReadData(hReq, buf, sizeof(buf), &read) && read > 0) {
                if (out.size() + read > max_bytes) { ok = false; break; }
                out.insert(out.end(), buf, buf + read);
            }
        }
    }
    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConn);
    return ok && !out.empty();
}

// ---- Desktop Shell Detection (for Win+D & true Desktop Mode) ----
static bool is_desktop_window(HWND hw) {
    if (!hw) return false;
    if (hw == GetShellWindow()) return true;
    wchar_t cls[64]{};
    GetClassNameW(hw, cls, 64);
    return wcscmp(cls, L"Progman") == 0 ||
           wcscmp(cls, L"WorkerW") == 0 ||
           wcscmp(cls, L"Shell_TrayWnd") == 0 ||
           wcscmp(cls, L"Shell_SecondaryTrayWnd") == 0;
}

// ---- Settings ----
struct Settings {
    bool tray_enabled    = true;
    bool start_minimized = false;
    bool always_on_top   = true; // true = Overlay (all windows + Win+D safe); false = Desktop layer only
    bool idle_mode       = false; // pause GIFs when a window is focused/maximized (disabled if always_on_top)
    bool lock_new_gifs   = false;
    bool restore_session = true;
    bool auto_update     = false;
    bool scroll_resize   = true;
    bool autostart       = false;
    double default_scale   = 1.0;
    double default_opacity = 1.0;
    double default_speed   = 1.0;
    AppTheme theme         = THEME_DARK;
    AppLang lang           = LANG_PT_BR;
};

// ---- Ultra-compact pre-rasterized animated thumbnail strip ----
struct ThumbStrip {
    int w = 0;
    int h = 0;
    std::vector<HBITMAP> frames;
    std::vector<UINT> delays_ms;
    size_t cur = 0;
    DWORD last_tick = 0;
    RECT last_rect{};
    bool rect_valid = false;

    ~ThumbStrip() { clear(); }

    void clear() {
        for (HBITMAP bm : frames) if (bm) DeleteObject(bm);
        frames.clear();
        delays_ms.clear();
        w = h = 0;
        cur = 0;
        rect_valid = false;
    }

    bool step(DWORD now) {
        if (frames.size() < 2) return false;
        UINT d = delays_ms.empty() ? 110 : delays_ms[cur % delays_ms.size()];
        if (now - last_tick < d) return false;
        last_tick = now;
        cur = (cur + 1) % frames.size();
        return true;
    }

    HBITMAP current() const {
        if (frames.empty()) return nullptr;
        return frames[cur % frames.size()];
    }
};

// Draw subtle dark transparency checkerboard behind thumbnail well
static void paint_checker_bg(Graphics &g, int w, int h, COLORREF c1, COLORREF c2, int cell = 8) {
    SolidBrush b1(Color(255, GetRValue(c1), GetGValue(c1), GetBValue(c1)));
    SolidBrush b2(Color(255, GetRValue(c2), GetGValue(c2), GetBValue(c2)));
    g.FillRectangle(&b1, 0, 0, w, h);
    if (c1 == c2) return;
    for (int y = 0; y < h; y += cell) {
        for (int x = ((y / cell) % 2) * cell; x < w; x += cell * 2) {
            g.FillRectangle(&b2, x, y, cell, cell);
        }
    }
}

static std::unique_ptr<ThumbStrip> decode_thumb_from_image(Image *im, int max_w, int max_h, int max_frames, COLORREF bg, COLORREF bg2, bool keep_alpha = false) {
    if (!im || im->GetLastStatus() != Ok) return nullptr;
    UINT dc = im->GetFrameDimensionsCount();
    if (dc == 0) return nullptr;
    std::vector<GUID> dims(dc);
    im->GetFrameDimensionsList(dims.data(), dc);
    GUID gid = dims[0];
    UINT fc = im->GetFrameCount(&gid);
    if (fc < 2) return nullptr; // strictly animated GIFs only

    int iw = (int)im->GetWidth();
    int ih = (int)im->GetHeight();
    if (iw <= 0 || ih <= 0) return nullptr;

    double sc = std::min((double)max_w / (double)iw, (double)max_h / (double)ih);
    if (sc > 1.0) sc = 1.0;
    int tw = std::max(1, (int)std::lround(iw * sc));
    int th = std::max(1, (int)std::lround(ih * sc));

    std::vector<UINT> raw_delays(fc, 100);
    UINT psize = im->GetPropertyItemSize(PropertyTagFrameDelay);
    if (psize > 0) {
        std::vector<uint8_t> pbuf(psize);
        auto *pi = reinterpret_cast<PropertyItem *>(pbuf.data());
        if (im->GetPropertyItem(PropertyTagFrameDelay, psize, pi) == Ok && pi->value) {
            UINT *vals = reinterpret_cast<UINT *>(pi->value);
            UINT n = std::min(fc, (UINT)(pi->length / sizeof(UINT)));
            for (UINT i = 0; i < n; i++) {
                UINT ms = vals[i] * 10;
                if (ms < 30) ms = 90;
                if (ms > 3000) ms = 3000;
                raw_delays[i] = ms;
            }
        }
    }

    int out_n = (int)std::min<UINT>(fc, (UINT)max_frames);
    auto strip = std::make_unique<ThumbStrip>();
    strip->w = tw;
    strip->h = th;
    strip->frames.reserve(out_n);
    strip->delays_ms.reserve(out_n);

    HDC hdcScreen = GetDC(nullptr);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = tw;
    bmi.bmiHeader.biHeight = -th;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    for (int i = 0; i < out_n; i++) {
        UINT src_idx = (out_n == (int)fc) ? (UINT)i : (UINT)(((uint64_t)i * fc) / out_n);
        UINT next_idx = (out_n == (int)fc) ? (UINT)(i + 1) : (UINT)(((uint64_t)(i + 1) * fc) / out_n);
        UINT acc_delay = 0;
        for (UINT k = src_idx; k < std::min(fc, std::max(src_idx + 1, next_idx)); k++)
            acc_delay += raw_delays[k];
        if (acc_delay < 50) acc_delay = 90;
        if (acc_delay > 1500) acc_delay = 1500;

        im->SelectActiveFrame(&gid, src_idx);
        void *bits = nullptr;
        HBITMAP hbm = CreateDIBSection(hdcMem, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!hbm) break;
        HGDIOBJ obm = SelectObject(hdcMem, hbm);
        {
            Graphics g(hdcMem);
            if (keep_alpha) {
                memset(bits, 0, (size_t)tw * (size_t)th * 4);
            } else {
                paint_checker_bg(g, tw, th, bg, bg2, 8);
            }
            g.SetCompositingMode(CompositingModeSourceOver);
            g.SetInterpolationMode(InterpolationModeBilinear);
            g.DrawImage(im, Rect(0, 0, tw, th));
        }
        if (keep_alpha && bits) {
            // Premultiply RGB by alpha for AlphaBlend (AC_SRC_ALPHA)
            uint8_t *px = static_cast<uint8_t *>(bits);
            size_t cnt = (size_t)tw * (size_t)th;
            for (size_t k = 0; k < cnt; k++) {
                uint32_t a = px[3];
                if (a == 0) { px[0] = px[1] = px[2] = 0; }
                else if (a < 255) {
                    px[0] = (uint8_t)((px[0] * a + 127) / 255);
                    px[1] = (uint8_t)((px[1] * a + 127) / 255);
                    px[2] = (uint8_t)((px[2] * a + 127) / 255);
                }
                px += 4;
            }
        }
        SelectObject(hdcMem, obm);
        strip->frames.push_back(hbm);
        strip->delays_ms.push_back(acc_delay);
    }

    DeleteDC(hdcMem);
    ReleaseDC(nullptr, hdcScreen);

    if (strip->frames.size() < 2) return nullptr;
    strip->last_tick = GetTickCount();
    return strip;
}

static std::unique_ptr<ThumbStrip> decode_thumb_file(const std::wstring &path, int max_w, int max_h, int max_frames, COLORREF bg, COLORREF bg2) {
    if (!file_exists_w(path)) return nullptr;
    auto im = std::unique_ptr<Image>(Image::FromFile(path.c_str(), FALSE));
    if (!im || im->GetLastStatus() != Ok) return nullptr;
    return decode_thumb_from_image(im.get(), max_w, max_h, max_frames, bg, bg2);
}

static std::unique_ptr<ThumbStrip> decode_thumb_resource(HINSTANCE hInst, UINT res_id, int max_w, int max_h, int max_frames, COLORREF bg) {
    HRSRC hr = FindResourceW(hInst, MAKEINTRESOURCEW(res_id), RT_RCDATA);
    if (!hr) return nullptr;
    HGLOBAL hg = LoadResource(hInst, hr);
    DWORD sz = SizeofResource(hInst, hr);
    if (!hg || sz == 0) return nullptr;
    const void *ptr = LockResource(hg);
    if (!ptr) return nullptr;

    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, sz);
    if (!hMem) return nullptr;
    void *dst = GlobalLock(hMem);
    memcpy(dst, ptr, sz);
    GlobalUnlock(hMem);

    IStream *stm = nullptr;
    if (FAILED(CreateStreamOnHGlobal(hMem, TRUE, &stm)) || !stm) {
        GlobalFree(hMem);
        return nullptr;
    }
    std::unique_ptr<ThumbStrip> out;
    {
        auto im = std::unique_ptr<Image>(Image::FromStream(stm, FALSE));
        if (im && im->GetLastStatus() == Ok)
            out = decode_thumb_from_image(im.get(), max_w, max_h, max_frames, bg, bg, true);
    }
    stm->Release();
    return out;
}

// ---- Animated GIF container (for on-screen overlays) ----
struct GifAsset {
    std::unique_ptr<Image> img;
    GUID dim_id{};
    UINT frame_count = 0;
    UINT cur_frame = 0;
    int width = 0;
    int height = 0;
    std::vector<UINT> delays_ms;

    bool load(const std::wstring &path) {
        auto im = std::unique_ptr<Image>(Image::FromFile(path.c_str(), FALSE));
        if (!im || im->GetLastStatus() != Ok) return false;
        UINT dc = im->GetFrameDimensionsCount();
        if (dc == 0) return false;
        std::vector<GUID> dims(dc);
        im->GetFrameDimensionsList(dims.data(), dc);
        GUID gid = dims[0];
        UINT fc = im->GetFrameCount(&gid);
        if (fc < 2) return false;

        delays_ms.assign(fc, 100);
        UINT psize = im->GetPropertyItemSize(PropertyTagFrameDelay);
        if (psize > 0) {
            std::vector<uint8_t> pbuf(psize);
            auto *pi = reinterpret_cast<PropertyItem *>(pbuf.data());
            if (im->GetPropertyItem(PropertyTagFrameDelay, psize, pi) == Ok && pi->value) {
                UINT *vals = reinterpret_cast<UINT *>(pi->value);
                UINT n = std::min(fc, (UINT)(pi->length / sizeof(UINT)));
                for (UINT i = 0; i < n; i++) {
                    UINT ms = vals[i] * 10;
                    if (ms < 20) ms = 100;
                    if (ms > 5000) ms = 5000;
                    delays_ms[i] = ms;
                }
            }
        }
        img = std::move(im);
        dim_id = gid;
        frame_count = fc;
        cur_frame = 0;
        width = (int)img->GetWidth();
        height = (int)img->GetHeight();
        return width > 0 && height > 0;
    }

    UINT next_frame() {
        if (!img || frame_count < 2) return 100;
        cur_frame = (cur_frame + 1) % frame_count;
        img->SelectActiveFrame(&dim_id, cur_frame);
        return delays_ms[cur_frame];
    }

    UINT current_delay() const {
        if (delays_ms.empty()) return 100;
        return delays_ms[cur_frame % delays_ms.size()];
    }
};

// ---- Overlay Item ----
struct OverlayItem {
    std::string id;
    std::wstring name;
    std::wstring path;
    std::string source = "local";
    int x = 200, y = 200;
    double scale = 1.0;
    double opacity = 1.0;
    double speed = 1.0;
    bool paused = false;
    bool locked = false;
    bool visible = true;
    bool flip_x = false;

    /* Refined visual animations */
    OverlayAnimMode anim_mode = OV_ANIM_NONE;
    ULONGLONG anim_start_ms = 0;
    bool removing = false;
    double despawn_tilt_dir = 1.0;
    bool flip_anim_active = false;
    ULONGLONG flip_start_ms = 0;
    double flip_from_sx = 1.0;
    double flip_to_sx = -1.0;
    UINT_PTR anim_timer_id = 0;

    std::unique_ptr<GifAsset> asset;
    std::unique_ptr<ThumbStrip> thumb;
    bool thumb_loading = false;
    bool thumb_failed = false;

    HWND hwnd = nullptr;
    UINT_PTR timer_id = 0;
    int surf_w = 128, surf_h = 128;
    bool internal_zorder = false;

    HDC buf_dc = nullptr;
    HBITMAP buf_bm = nullptr;
    HGDIOBJ buf_old = nullptr;
    void *buf_bits = nullptr;
    int buf_w = 0, buf_h = 0;

    bool dragging = false;
    int drag_off_x = 0, drag_off_y = 0;

    void free_dib() {
        if (buf_dc) {
            if (buf_old) { SelectObject(buf_dc, buf_old); buf_old = nullptr; }
            if (buf_bm)  { DeleteObject(buf_bm); buf_bm = nullptr; }
            DeleteDC(buf_dc);
            buf_dc = nullptr;
        }
        buf_bits = nullptr;
        buf_w = buf_h = 0;
    }

    bool ensure_dib(HDC hdcScreen, int w, int h) {
        if (buf_dc && buf_bm && buf_w == w && buf_h == h) return true;
        free_dib();
        buf_dc = CreateCompatibleDC(hdcScreen);
        if (!buf_dc) return false;
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        buf_bm = CreateDIBSection(buf_dc, &bmi, DIB_RGB_COLORS, &buf_bits, nullptr, 0);
        if (!buf_bm) { free_dib(); return false; }
        buf_old = SelectObject(buf_dc, buf_bm);
        buf_w = w; buf_h = h;
        return true;
    }
};

// ---- Online Catalog (8 verified anime GIF sources!) ----
enum OnlineSource {
    SRC_SAFEBOORU = 0,
    SRC_DANBOORU  = 1,
    SRC_NEKOS     = 2,
    SRC_OTAKUGIFS = 3,
    SRC_KAWAII    = 4,
    SRC_CHIBI     = 5,
    SRC_PURRBOT   = 6,
    SRC_NEKOSLIFE = 7
};

struct OnlineItem {
    uint64_t uid = 0;
    std::string title;
    std::string url;
    std::string source_name;
    std::wstring cache_path;
    bool loaded = false;
    bool failed = false;
    bool queued = false;
    std::unique_ptr<ThumbStrip> preview;
};

struct LibraryItem {
    std::wstring path;
    std::wstring name;
    std::unique_ptr<ThumbStrip> preview;
};

enum LauncherTab {
    TAB_ACTIVE   = 0,
    TAB_LIBRARY  = 1,
    TAB_ONLINE   = 2,
    TAB_SETTINGS = 3,
    TAB_ABOUT    = 4
};

struct CtxHit {
    RECT rc;
    int act;
    double val;
    std::wstring label;
    bool destructive = false;
    bool active = false;
};

struct CtxMenuState {
    HWND hwnd = nullptr;
    std::string overlay_id;
    int width = 258;
    int height = 368;
    int hover_idx = -1;
    int drag_slider = -1; // 0 = scale, 1 = opacity
    bool closing = false;
    double anim_t = 1.0;
    ULONGLONG anim_start_ms = 0;
    ULONGLONG close_start_ms = 0;
    ULONGLONG last_anim_ms = 0;
    ULONGLONG open_ms = 0;
    std::vector<double> hover_t;
    std::vector<double> active_t;
    double slider_halo_t[2] = {0.0, 0.0};
    double speed_pill_pos = 1.0;
    double speed_pill_tgt = 1.0;
    std::vector<CtxHit> hits;
};

struct SliderPopupState {
    HWND hwnd = nullptr;
    std::string overlay_id;
    int mode = 0; // 0 = scale, 1 = opacity
    bool dragging = false;
};

struct PreviewJob {
    uint64_t gen;
    uint64_t uid;
    std::string url;
    std::wstring cpath;
};

// ---- Global App State ----
struct App {
    HINSTANCE hInst = nullptr;
    ULONG_PTR gdiToken = 0;
    HICON hIcon = nullptr;
    HICON hIconSm = nullptr;
    HICON hIconTray = nullptr;
    std::unique_ptr<Bitmap> logo_bmp;
    IStream *logo_stream = nullptr;
    HFONT fTitle = nullptr, fSub = nullptr, fBody = nullptr, fBold = nullptr, fSm = nullptr, fMini = nullptr;
    std::vector<HANDLE> loaded_fonts;
    std::unique_ptr<PrivateFontCollection> gdiplus_fonts;
    HDC scratch_dc = nullptr; // Reusable DC for zero-churn thumbnail blits
    DWORD thumb_last_step_ms = 0;

    // Cached GDI brushes & pens
    HBRUSH brBg = nullptr, brSidebar = nullptr, brCard = nullptr, brCardHov = nullptr;
    HBRUSH brInput = nullptr, brWell = nullptr, brBtnDark = nullptr, brPillBg = nullptr, brTrack = nullptr;
    HBRUSH brAccent = nullptr, brAccentHi = nullptr, brAccentDim = nullptr;
    HBRUSH brPink = nullptr, brPinkDim = nullptr, brWarnDim = nullptr, brWhite = nullptr;
    HPEN penBorder = nullptr, penDivider = nullptr, penWell = nullptr;
    HPEN penAccentHi = nullptr, penPink = nullptr, penNull = nullptr, penKnobBg = nullptr;

    // Persistent launcher back-buffer
    HDC back_dc = nullptr;
    HBITMAP back_bm = nullptr;
    HGDIOBJ back_old = nullptr;
    int back_w = 0, back_h = 0;

    // Pre-rendered soft radial pink gradient sprites (zero std::exp() per frame -> silky ~30 FPS!)
    static const int ORB_BLOB_SIZE = 256;
    std::unique_ptr<Bitmap> orb_blobs[3];
    bool orb_blobs_light = false;
    bool orb_blobs_ready = false;
    double orb_t = 0.0;
    ULONGLONG orb_last_ms = 0;

    // DPI scaling (Per-Monitor V2)
    float dpi_scale = 1.0f;

    // Smooth UI animations (auto-stops when settled -> 0% idle CPU)
    bool ui_anim_on = false;
    double tab_anim_t = 1.0;
    DWORD tab_anim_start = 0;
    float toggle_anim[9]{};
    bool toggle_anim_init = false;

    // WinEvent hook for Win+D / desktop-mode z-order sync + Idle Mode (0% CPU!)
    HWINEVENTHOOK fg_hook = nullptr;
    bool desktop_is_fg = false;
    bool idle_paused = false;
    bool update_checking = false;
    bool update_silent = false;
    bool update_available = false;

    std::wstring config_dir, config_path, library_dir, cache_dir;
    Settings settings;
    bool all_paused = false;
    bool all_hidden = false;
    std::atomic<bool> quitting{false};
    std::atomic<HWND> launcher_atomic{nullptr};
    uint64_t seq = 1;

    std::vector<std::unique_ptr<OverlayItem>> overlays;
    std::vector<std::unique_ptr<OverlayItem>> despawning;
    std::vector<std::unique_ptr<LibraryItem>> library;
    std::atomic<uint64_t> lib_gen{1};
    bool library_loaded = false;
    bool library_loading = false;

    std::vector<std::unique_ptr<OnlineItem>> online;
    std::set<std::string> dl_inflight; // prevents duplicate downloads/overlays on double-click
    OnlineSource online_src = SRC_SAFEBOORU;
    std::string online_cat = "Chibi Transparente";
    int online_page = 0;
    std::atomic<uint64_t> online_gen{1};
    bool online_loading = false;
    std::string replace_target_id;
    int online_content_top = 120;

    // Bounded preview worker pool
    std::mutex pq_mtx;
    std::condition_variable pq_cv;
    std::deque<PreviewJob> pq;
    std::vector<std::thread> workers;

    // Embedded comical transparent chibi mascot GIF for empty state
    std::unique_ptr<ThumbStrip> mascot;

    NOTIFYICONDATAW nid{};
    bool tray_added = false;

    HWND launcher = nullptr;
    HWND search_edit = nullptr;
    HWND src_combo = nullptr;
    LauncherTab tab = TAB_ACTIVE;
    int scroll_y = 0;
    int content_h = 0;
    int content_top = 120;
    std::wstring toast_text;
    DWORD toast_until = 0;
    bool launcher_anim_on = false;

    struct Hit {
        RECT rc;
        int kind;
        int index;
        std::string str;
    };
    std::vector<Hit> hits;
    int hover_hit = -1;
    int dragging_card_slider = -1;

    SliderPopupState slider_popup;
    CtxMenuState ctx_menu;

    void init_gdi_cache() {
        brBg        = CreateSolidBrush(CLR_BG);
        brSidebar   = CreateSolidBrush(CLR_SIDEBAR);
        brCard      = CreateSolidBrush(CLR_CARD);
        brCardHov   = CreateSolidBrush(CLR_CARD_HOV);
        brInput     = CreateSolidBrush(CLR_INPUT);
        brWell      = CreateSolidBrush(CLR_WELL);
        brBtnDark   = CreateSolidBrush(CLR_BTN_DARK);
        brPillBg    = CreateSolidBrush(CLR_PILL_BG);
        brTrack     = CreateSolidBrush(CLR_TRACK_BG);
        brAccent    = CreateSolidBrush(CLR_ACCENT);
        brAccentHi  = CreateSolidBrush(CLR_ACCENT_HI);
        brAccentDim = CreateSolidBrush(CLR_ACCENT_DIM);
        brPink      = CreateSolidBrush(CLR_PINK);
        brPinkDim   = CreateSolidBrush(CLR_PINK_DIM);
        brWarnDim   = CreateSolidBrush(CLR_WARN_DIM);
        brWhite     = CreateSolidBrush(RGB(255, 255, 255));
        penBorder   = CreatePen(PS_SOLID, 1, CLR_BORDER);
        penDivider  = CreatePen(PS_SOLID, 1, CLR_DIVIDER);
        penWell     = CreatePen(PS_SOLID, 1, RGB(34, 42, 60));
        penAccentHi = CreatePen(PS_SOLID, 1, CLR_ACCENT_HI);
        penPink     = CreatePen(PS_SOLID, 1, CLR_PINK);
        penKnobBg   = CreatePen(PS_SOLID, 1, CLR_BG);
        penNull     = (HPEN)GetStockObject(NULL_PEN);
    }

    void free_gdi_cache() {
        HBRUSH bs[] = { brBg, brSidebar, brCard, brCardHov, brInput, brWell, brBtnDark, brPillBg, brTrack, brAccent, brAccentHi, brAccentDim, brPink, brPinkDim, brWarnDim, brWhite };
        for (auto b : bs) if (b) DeleteObject(b);
        HPEN ps[] = { penBorder, penDivider, penWell, penAccentHi, penPink, penKnobBg };
        for (auto p : ps) if (p) DeleteObject(p);
        free_backbuffer();
    }

    void free_backbuffer() {
        if (back_dc) {
            if (back_old) { SelectObject(back_dc, back_old); back_old = nullptr; }
            if (back_bm)  { DeleteObject(back_bm); back_bm = nullptr; }
            DeleteDC(back_dc);
            back_dc = nullptr;
        }
        back_w = back_h = 0;
        if (scratch_dc) {
            DeleteDC(scratch_dc);
            scratch_dc = nullptr;
        }
    }

    HDC get_scratch_dc(HDC ref) {
        if (!scratch_dc) scratch_dc = CreateCompatibleDC(ref);
        return scratch_dc;
    }

    bool ensure_backbuffer(HDC ref, int w, int h) {
        if (back_dc && back_bm && back_w == w && back_h == h) return true;
        free_backbuffer();
        back_dc = CreateCompatibleDC(ref);
        if (!back_dc) return false;
        back_bm = CreateCompatibleBitmap(ref, w, h);
        if (!back_bm) { free_backbuffer(); return false; }
        back_old = SelectObject(back_dc, back_bm);
        back_w = w; back_h = h;
        return true;
    }
};

static App G;

static inline std::wstring TW(StrId id) {
    return utf8_to_wide(tr_lang(G.settings.lang, id));
}

static inline int DPI(int v) {
    return (int)std::lround((float)v * G.dpi_scale);
}

static void refresh_dpi(HWND hwnd) {
    UINT dpi = 96;
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) {
        using GetDpiForWindowFn = UINT (WINAPI *)(HWND);
        auto fn = reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(u32, "GetDpiForWindow"));
        if (fn && hwnd) dpi = fn(hwnd);
    }
    if (dpi == 0) dpi = 96;
    G.dpi_scale = std::clamp((float)dpi / 96.0f, 1.0f, 3.0f);
}

static void rebuild_fonts() {
    HFONT old[] = { G.fTitle, G.fSub, G.fBody, G.fBold, G.fSm, G.fMini };
    for (HFONT f : old) if (f) DeleteObject(f);
    auto make_font = [](int h, int w, const wchar_t *primary, const wchar_t *fallback) -> HFONT {
        int sh = -std::max(8, DPI(h));
        HFONT f = CreateFontW(sh, 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, primary);
        if (!f) f = CreateFontW(sh, 0, 0, 0, w, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, fallback);
        return f;
    };
    G.fTitle = make_font(25, FW_BOLD,     L"Bricolage Grotesque", L"Segoe UI");
    G.fSub   = make_font(14, FW_SEMIBOLD, L"Plus Jakarta Sans",   L"Segoe UI");
    G.fBody  = make_font(13, FW_NORMAL,   L"Plus Jakarta Sans",   L"Segoe UI");
    G.fBold  = make_font(13, FW_SEMIBOLD, L"Plus Jakarta Sans",   L"Segoe UI");
    G.fSm    = make_font(11, FW_MEDIUM,   L"Plus Jakarta Sans",   L"Segoe UI");
    G.fMini  = make_font(10, FW_MEDIUM,   L"Plus Jakarta Sans",   L"Segoe UI");
}

static void apply_theme_now() {
    bool light = (G.settings.theme == THEME_LIGHT) ? true
               : (G.settings.theme == THEME_DARK)  ? false
               : detect_win_system_light();
    apply_palette_for_theme(light);
    G.orb_blobs_ready = false; // regenerate radial pink sprites for new theme
    G.free_gdi_cache();
    G.init_gdi_cache();
    if (G.launcher) {
        BOOL dark = light ? FALSE : TRUE;
        DwmSetWindowAttribute(G.launcher, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));
        DWORD corner = DWMWCP_ROUND;
        DwmSetWindowAttribute(G.launcher, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));
        if (G.search_edit) InvalidateRect(G.search_edit, nullptr, TRUE);
        if (G.src_combo) InvalidateRect(G.src_combo, nullptr, TRUE);
        InvalidateRect(G.launcher, nullptr, FALSE);
    }
    if (G.ctx_menu.hwnd) InvalidateRect(G.ctx_menu.hwnd, nullptr, FALSE);
}

static std::wstring get_downloads_dir() {
    wchar_t dl[MAX_PATH]{};
    PWSTR p = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &p)) && p) {
        std::wstring out(p);
        CoTaskMemFree(p);
        mkdir_p_w(out);
        return out;
    }
    SHGetFolderPathW(nullptr, CSIDL_PROFILE, nullptr, 0, dl);
    std::wstring out = std::wstring(dl) + L"\\Downloads";
    mkdir_p_w(out);
    return out;
}

static bool save_file_with_dialog(const std::wstring &src, const std::wstring &pref_name,
                                  const wchar_t *filter, const wchar_t *def_ext, std::wstring &out_name) {
    if (!file_exists_w(src)) return false;
    std::wstring dl = get_downloads_dir();
    std::wstring clean = sanitize_filename_w(pref_name.empty() ? basename_w(src) : pref_name);
    wchar_t buf[MAX_PATH]{};
    wcsncpy_s(buf, clean.c_str(), _TRUNCATE);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = G.launcher;
    ofn.lpstrFilter = filter;
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = dl.c_str();
    ofn.lpstrDefExt = def_ext;
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetSaveFileNameW(&ofn)) return false;
    if (!CopyFileW(src.c_str(), buf, FALSE)) return false;
    out_name = basename_w(buf);
    return true;
}

static bool save_file_to_downloads(const std::wstring &src, const std::wstring &pref_name, std::wstring &out_name) {
    return save_file_with_dialog(src, pref_name,
                                 L"GIF/PNG Animado\0*.gif;*.png;*.apng\0Todos os Arquivos\0*.*\0",
                                 L"gif", out_name);
}

static int parse_semver_num(const char *&p) {
    int v = 0;
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
    if (*p == '.') p++;
    return v;
}

static bool is_newer_ver(const std::string &remote, const char *local) {
    const char *r = remote.c_str();
    const char *l = local;
    if (*r == 'v' || *r == 'V') r++;
    if (*l == 'v' || *l == 'V') l++;
    for (int i = 0; i < 3; i++) {
        int rv = parse_semver_num(r);
        int lv = parse_semver_num(l);
        if (rv > lv) return true;
        if (rv < lv) return false;
    }
    return false;
}

static bool is_our_window(HWND hw) {
    if (!hw) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hw, &pid);
    return pid == GetCurrentProcessId();
}

static void start_ui_anim_burst() {
    if (G.launcher && !G.ui_anim_on) {
        SetTimer(G.launcher, TIMER_UI_ANIM, 16, nullptr);
        G.ui_anim_on = true;
    }
}

static const wchar_t *APP_GITHUB_URL_W = L"https://github.com/gifanima/gifanima";

static void open_github_url() {
    ShellExecuteW(G.launcher, L"open", APP_GITHUB_URL_W, nullptr, nullptr, SW_SHOWNORMAL);
}

static void load_embedded_font(HINSTANCE hInst, UINT res_id) {
    HRSRC hr = FindResourceW(hInst, MAKEINTRESOURCEW(res_id), RT_RCDATA);
    if (!hr) return;
    HGLOBAL hg = LoadResource(hInst, hr);
    DWORD sz = SizeofResource(hInst, hr);
    if (!hg || sz == 0) return;
    const void *ptr = LockResource(hg);
    if (!ptr) return;
    DWORD installed = 0;
    HANDLE fh = AddFontMemResourceEx(const_cast<void *>(ptr), sz, nullptr, &installed);
    if (fh) G.loaded_fonts.push_back(fh);
    if (!G.gdiplus_fonts) G.gdiplus_fonts = std::make_unique<PrivateFontCollection>();
    G.gdiplus_fonts->AddMemoryFont(ptr, (INT)sz);
}

// ---- Forward Declarations ----
static void render_overlay(OverlayItem *ov, bool update_zorder = false);
static void apply_overlay_layer(OverlayItem *ov);
static void apply_all_overlay_layers();
static void schedule_overlay_timer(OverlayItem *ov);
static void save_config();
static void schedule_save();
static void create_overlay_window(OverlayItem *ov);
static void show_launcher();
static void hide_launcher_low_ram();
static void switch_tab(LauncherTab t);
static void refresh_cardview();
static void show_toast(const std::wstring &msg);
static void start_online_fetch(OnlineSource src, const std::string &cat, bool append);
static void load_library_async();
static void request_active_thumb(OverlayItem *ov);
static void load_embedded_logo(HINSTANCE hInst) {
    HRSRC hr = FindResourceW(hInst, MAKEINTRESOURCEW(IDR_LOGO_PNG), RT_RCDATA);
    if (!hr) return;
    HGLOBAL hg = LoadResource(hInst, hr);
    DWORD sz = SizeofResource(hInst, hr);
    if (!hg || sz == 0) return;
    const void *ptr = LockResource(hg);
    if (!ptr) return;
    HGLOBAL hcopy = GlobalAlloc(GMEM_MOVEABLE, sz);
    if (!hcopy) return;
    void *dst = GlobalLock(hcopy);
    if (dst) {
        memcpy(dst, ptr, sz);
        GlobalUnlock(hcopy);
        IStream *st = nullptr;
        if (CreateStreamOnHGlobal(hcopy, TRUE, &st) == S_OK && st) {
            auto bmp = std::make_unique<Bitmap>(st);
            if (bmp->GetLastStatus() == Ok && bmp->GetWidth() > 0) {
                G.logo_bmp = std::move(bmp);
                G.logo_stream = st;
            } else {
                st->Release();
            }
        } else {
            GlobalFree(hcopy);
        }
    } else {
        GlobalFree(hcopy);
    }
}

static void draw_sharp_logo(HDC hdc, int x, int y, int size) {
    if (G.logo_bmp) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.DrawImage(G.logo_bmp.get(), x, y, size, size);
    } else if (G.hIcon) {
        DrawIconEx(hdc, x, y, G.hIcon, size, size, 0, nullptr, DI_NORMAL);
    }
}

static bool is_autostart_enabled();
static void apply_autostart(bool enable);
static void layout_native_controls();
static void enqueue_preview_job(uint64_t gen, uint64_t uid, const std::string &url, const std::wstring &cpath);
static void ensure_mascot_loaded();

static void update_idle_state_win(HWND fg) {
    bool want = false;
    /* Idle mode is automatically disabled when always_on_top is enabled */
    if (G.settings.idle_mode && !G.settings.always_on_top) {
        if (!fg) fg = GetForegroundWindow();
        if (fg && !is_desktop_window(fg) && !is_our_window(fg) && !IsIconic(fg) && IsWindowVisible(fg)) {
            want = true;
        }
    }
    if (want != G.idle_paused) {
        G.idle_paused = want;
        for (auto &o : G.overlays) schedule_overlay_timer(o.get());
        refresh_cardview();
    }
}

static void trim_working_set() {
    SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1);
}

static void init_paths() {
    wchar_t buf[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, buf);
    G.config_dir  = std::wstring(buf) + L"\\gifanima";
    G.config_path = G.config_dir + L"\\config.json";
    G.library_dir = G.config_dir + L"\\library";

    wchar_t lbuf[MAX_PATH]{};
    SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, lbuf);
    G.cache_dir = std::wstring(lbuf) + L"\\gifanima\\cache";

    mkdir_p_w(G.config_dir);
    mkdir_p_w(G.library_dir);
    mkdir_p_w(G.cache_dir);
}

// ---- WinEventHook: keeps overlays strictly in Overlay Mode (Win+D safe!) or Desktop Layer! ----
static void CALLBACK ForegroundWinEventProc(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    HWND tgt = G.launcher_atomic.load();
    if (!tgt || G.quitting.load()) return;
    PostMessageW(tgt, WM_APP_FOREGROUND, 0, (LPARAM)hwnd);
}

static void apply_overlay_layer(OverlayItem *ov) {
    if (!ov || !ov->hwnd) return;
    if (!ov->visible || G.all_hidden) {
        ov->internal_zorder = true;
        ShowWindow(ov->hwnd, SW_HIDE);
        ov->internal_zorder = false;
        return;
    }

    ov->internal_zorder = true;
    LONG_PTR ex = GetWindowLongPtrW(ov->hwnd, GWL_EXSTYLE);

    if (G.settings.always_on_top) {
        // OVERLAY MODE: always above ALL windows including Win+D Show Desktop
        if (!(ex & WS_EX_TOPMOST)) {
            SetWindowLongPtrW(ov->hwnd, GWL_EXSTYLE, ex | WS_EX_TOPMOST);
        }
        SetWindowPos(ov->hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    } else {
        // DESKTOP MODE: strictly BEHIND normal windows, visible on desktop (Win+D / wallpaper)
        if (ex & WS_EX_TOPMOST) {
            SetWindowLongPtrW(ov->hwnd, GWL_EXSTYLE, ex & ~WS_EX_TOPMOST);
            SetWindowPos(ov->hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
        if (G.desktop_is_fg) {
            // User is looking at the desktop (e.g. Win+D): keep visible above wallpaper
            SetWindowPos(ov->hwnd, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        } else {
            // Normal window is active: sink behind ALL normal windows onto the desktop layer
            SetWindowPos(ov->hwnd, HWND_BOTTOM, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
    ov->internal_zorder = false;
}

static void apply_all_overlay_layers() {
    for (auto &ov : G.overlays) apply_overlay_layer(ov.get());
}

// ---- Bounded Preview Worker Pool ----
static void start_preview_workers() {
    if (!G.workers.empty()) return;
    for (int i = 0; i < PREVIEW_WORKERS; i++) {
        G.workers.emplace_back([]() {
            while (true) {
                PreviewJob job;
                {
                    std::unique_lock<std::mutex> lk(G.pq_mtx);
                    G.pq_cv.wait(lk, []() { return G.quitting.load() || !G.pq.empty(); });
                    if (G.quitting.load()) return;
                    job = std::move(G.pq.front());
                    G.pq.pop_front();
                }
                if (job.gen != G.online_gen.load()) continue;
                bool ok = file_exists_w(job.cpath);
                if (!ok) {
                    std::vector<uint8_t> data;
                    if (http_get_bytes(job.url, data) && is_gif_magic(data.data(), data.size())) {
                        FILE *fp = _wfopen(job.cpath.c_str(), L"wb");
                        if (fp) { fwrite(data.data(), 1, data.size(), fp); fclose(fp); ok = true; }
                    }
                }
                if (job.gen != G.online_gen.load() || G.quitting.load()) continue;
                ThumbStrip *strip = nullptr;
                if (ok) {
                    auto s = decode_thumb_file(job.cpath, THUMB_MAX_W, THUMB_MAX_H, THUMB_MAX_FRAMES, CLR_WELL, CLR_WELL_CHK);
                    if (s) strip = s.release();
                }
                HWND tgt = G.launcher_atomic.load();
                if (!G.quitting.load() && job.gen == G.online_gen.load() && tgt) {
                    auto *res = new std::tuple<uint64_t, uint64_t, ThumbStrip *>(job.gen, job.uid, strip);
                    if (!PostMessageW(tgt, WM_APP_PREVIEW_DONE, 0, (LPARAM)res)) {
                        delete strip;
                        delete res;
                    }
                } else {
                    delete strip;
                }
            }
        });
    }
}

static void stop_preview_workers() {
    G.quitting = true;
    G.pq_cv.notify_all();
    for (auto &t : G.workers) {
        if (t.joinable()) t.join();
    }
    G.workers.clear();
}

static void enqueue_preview_job(uint64_t gen, uint64_t uid, const std::string &url, const std::wstring &cpath) {
    start_preview_workers();
    {
        std::lock_guard<std::mutex> lk(G.pq_mtx);
        G.pq.push_back({gen, uid, url, cpath});
    }
    G.pq_cv.notify_one();
}

static void clear_pending_preview_jobs() {
    std::lock_guard<std::mutex> lk(G.pq_mtx);
    G.pq.clear();
}

static bool copy_to_library(const std::wstring &src, const std::wstring &pref_name, std::wstring &out_dest) {
    if (!is_animated_gif_file(src)) return false;
    bool inside_lib = (src.size() == G.library_dir.size() && _wcsicmp(src.c_str(), G.library_dir.c_str()) == 0) ||
                      (src.size() > G.library_dir.size() &&
                       _wcsnicmp(src.c_str(), G.library_dir.c_str(), G.library_dir.size()) == 0 &&
                       (src[G.library_dir.size()] == L'\\' || src[G.library_dir.size()] == L'/'));
    if (inside_lib) { out_dest = src; return true; }
    std::wstring clean = sanitize_filename_w(pref_name.empty() ? basename_w(src) : pref_name);
    if (!is_gif_path(clean)) clean += L".gif";
    std::wstring dst = G.library_dir + L"\\" + clean;
    if (file_exists_w(dst)) {
        size_t dot = clean.find_last_of(L'.');
        std::wstring stem = dot != std::wstring::npos ? clean.substr(0, dot) : clean;
        dst = G.library_dir + L"\\" + stem + L"_" + std::to_wstring(GetTickCount64() % 1000000) + L".gif";
    }
    if (!CopyFileW(src.c_str(), dst.c_str(), FALSE)) return false;
    out_dest = dst;
    return true;
}

static OverlayItem *find_overlay(const std::string &id) {
    for (auto &o : G.overlays) if (!o->removing && o->id == id) return o.get();
    return nullptr;
}

static void start_overlay_anim_timer(OverlayItem *ov) {
    if (!ov || !ov->hwnd) return;
    if (!ov->anim_timer_id) {
        ov->anim_timer_id = SetTimer(ov->hwnd, TIMER_OV_ANIM, 16, nullptr);
    }
}

static void stop_overlay_anim_timer(OverlayItem *ov) {
    if (!ov || !ov->hwnd || !ov->anim_timer_id) return;
    KillTimer(ov->hwnd, TIMER_OV_ANIM);
    ov->anim_timer_id = 0;
}

static void start_overlay_flip(OverlayItem *ov) {
    if (!ov || ov->removing) return;
    double cur_sx = ov->flip_x ? -1.0 : 1.0;
    if (ov->flip_anim_active) {
        double p = std::clamp((double)(GetTickCount64() - ov->flip_start_ms) / 220.0, 0.0, 1.0);
        double e = p < 0.5 ? 4.0 * p * p * p : 1.0 - std::pow(-2.0 * p + 2.0, 3.0) / 2.0;
        cur_sx = ov->flip_from_sx + (ov->flip_to_sx - ov->flip_from_sx) * e;
    }
    ov->flip_x = !ov->flip_x;
    ov->flip_from_sx = cur_sx;
    ov->flip_to_sx = ov->flip_x ? -1.0 : 1.0;
    ov->flip_start_ms = GetTickCount64();
    ov->flip_anim_active = true;
    render_overlay(ov, false);
    start_overlay_anim_timer(ov);
}

static void overlay_compute_size(OverlayItem *ov) {
    if (!ov || !ov->asset) return;
    ov->surf_w = std::clamp((int)std::lround(ov->asset->width * ov->scale), 24, 2400);
    ov->surf_h = std::clamp((int)std::lround(ov->asset->height * ov->scale), 24, 2400);
}

static OverlayItem *add_overlay(const std::wstring &path, const std::wstring &name,
                                const std::string &source, const std::string &fixed_id = "") {
    // Prevent accidental duplicate ID restoration
    if (!fixed_id.empty() && find_overlay(fixed_id)) return nullptr;

    auto asset = std::make_unique<GifAsset>();
    if (!asset->load(path)) return nullptr;

    auto ov = std::make_unique<OverlayItem>();
    ov->id = fixed_id.empty() ? ("gif_" + std::to_string(GetTickCount64()) + "_" + std::to_string(G.seq++)) : fixed_id;
    ov->name = name.empty() ? pretty_name_from_path(path) : name;
    ov->path = path;
    ov->source = source.empty() ? "local" : source;
    ov->scale = std::clamp(G.settings.default_scale, 0.15, 3.5);
    int longest = std::max(asset->width, asset->height);
    if (longest > 360 && std::fabs(ov->scale - 1.0) < 0.01) {
        ov->scale = std::clamp(280.0 / (double)longest, 0.25, 1.0);
    }
    ov->opacity = std::clamp(G.settings.default_opacity, 0.15, 1.0);
    ov->speed   = std::clamp(G.settings.default_speed, 0.25, 3.0);
    ov->locked  = G.settings.lock_new_gifs;
    ov->visible = true;
    ov->despawn_tilt_dir = (G.seq & 1) ? 1.0 : -1.0;
    if (fixed_id.empty()) {
        ov->anim_mode = OV_ANIM_SPAWN;
        ov->anim_start_ms = GetTickCount64();
    }
    ov->asset   = std::move(asset);
    overlay_compute_size(ov.get());

    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    int off = ((int)G.overlays.size() % 6) * 32 - 60;
    ov->x = std::clamp((sw - ov->surf_w) / 2 + off, 0, std::max(0, sw - ov->surf_w));
    ov->y = std::clamp((sh - ov->surf_h) / 2 + off, 0, std::max(0, sh - ov->surf_h));

    OverlayItem *raw = ov.get();
    G.overlays.push_back(std::move(ov));
    return raw;
}

static void destroy_overlay_wnd(OverlayItem *ov) {
    if (!ov) return;
    if (ov->hwnd) {
        if (ov->timer_id) { KillTimer(ov->hwnd, ov->timer_id); ov->timer_id = 0; }
        if (ov->anim_timer_id) { KillTimer(ov->hwnd, TIMER_OV_ANIM); ov->anim_timer_id = 0; }
        DestroyWindow(ov->hwnd);
        ov->hwnd = nullptr;
    }
    ov->free_dib();
    ov->thumb.reset();
}

static void remove_overlay(const std::string &id, bool immediate = false) {
    for (auto it = G.overlays.begin(); it != G.overlays.end(); ++it) {
        if ((*it)->id == id) {
            if (G.ctx_menu.hwnd && G.ctx_menu.overlay_id == id) DestroyWindow(G.ctx_menu.hwnd);
            std::unique_ptr<OverlayItem> doomed = std::move(*it);
            G.overlays.erase(it);
            if (!immediate && doomed->hwnd && doomed->visible && !G.all_hidden && IsWindowVisible(doomed->hwnd)) {
                doomed->removing = true;
                doomed->anim_mode = OV_ANIM_DESPAWN;
                doomed->anim_start_ms = GetTickCount64();
                OverlayItem *raw = doomed.get();
                G.despawning.push_back(std::move(doomed));
                start_overlay_anim_timer(raw);
            } else {
                destroy_overlay_wnd(doomed.get());
            }
            save_config();
            if (G.overlays.empty() && G.launcher && IsWindowVisible(G.launcher)) {
                ensure_mascot_loaded();
            }
            refresh_cardview();
            return;
        }
    }
}

static void replace_overlay_file(OverlayItem *ov, const std::wstring &path,
                                 const std::wstring &name, const std::string &src) {
    auto na = std::make_unique<GifAsset>();
    if (!na->load(path)) {
        show_toast(TW(STR_TOAST_STATIC_IGNORED));
        return;
    }
    ov->asset = std::move(na);
    ov->thumb.reset();
    ov->thumb_loading = false;
    ov->thumb_failed = false;
    ov->path = path;
    ov->name = name.empty() ? pretty_name_from_path(path) : name;
    ov->source = src;
    ov->anim_mode = OV_ANIM_REPLACE_IN;
    ov->anim_start_ms = GetTickCount64();
    overlay_compute_size(ov);
    render_overlay(ov, true);
    schedule_overlay_timer(ov);
    start_overlay_anim_timer(ov);
    if (G.launcher && IsWindowVisible(G.launcher) && G.tab == TAB_ACTIVE) request_active_thumb(ov);
    save_config();
    refresh_cardview();
    show_toast(TW(STR_TOAST_REPLACED));
}

// ---- Render Layered Per-Pixel Alpha Overlay (with refined spawn/despawn/flip/replace animations) ----
static void draw_overlay_frame_gdiplus(Graphics &g, OverlayItem *ov, int w, int h,
                                       double &out_alpha_mul) {
    g.SetCompositingMode(CompositingModeSourceOver);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetInterpolationMode(InterpolationModeBilinear);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);

    ULONGLONG tnow = GetTickCount64();
    double anim_scale = 1.0;
    double anim_alpha = 1.0;
    double anim_dy = 0.0;
    double anim_rot_deg = 0.0;
    double ripple_p = -1.0;
    double ripple_strength = 0.0;

    if (ov->anim_mode == OV_ANIM_SPAWN) {
        double p = std::clamp((double)(tnow - ov->anim_start_ms) / 280.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->anim_mode = OV_ANIM_NONE;
        } else {
            double c1 = 1.48, c3 = c1 + 1.0;
            double e = 1.0 + c3 * std::pow(p - 1.0, 3.0) + c1 * std::pow(p - 1.0, 2.0);
            anim_scale = 0.42 + (1.0 - 0.42) * e;
            anim_alpha = std::clamp(p * 1.8, 0.0, 1.0);
            ripple_p = p;
            ripple_strength = 0.36;
        }
    } else if (ov->anim_mode == OV_ANIM_DESPAWN) {
        double p = std::clamp((double)(tnow - ov->anim_start_ms) / 190.0, 0.0, 1.0);
        double e = p * p * p;
        anim_scale = 1.0 - 0.70 * e;
        anim_dy = -16.0 * e;
        anim_rot_deg = (0.10 * 180.0 / 3.14159265358979323846) * ov->despawn_tilt_dir * e;
        anim_alpha = std::clamp((1.0 - p) * (1.0 - p * 0.25), 0.0, 1.0);
    } else if (ov->anim_mode == OV_ANIM_REPLACE_IN) {
        double p = std::clamp((double)(tnow - ov->anim_start_ms) / 260.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->anim_mode = OV_ANIM_NONE;
        } else {
            double c1 = 1.15, c3 = c1 + 1.0;
            double e = 1.0 + c3 * std::pow(p - 1.0, 3.0) + c1 * std::pow(p - 1.0, 2.0);
            anim_scale = 0.78 + (1.0 - 0.78) * e;
            anim_alpha = std::clamp(0.35 + 0.65 * p, 0.0, 1.0);
            ripple_p = p;
            ripple_strength = 0.42;
        }
    }

    double flip_sx = ov->flip_x ? -1.0 : 1.0;
    double flip_sy = 1.0;
    if (ov->flip_anim_active) {
        double p = std::clamp((double)(tnow - ov->flip_start_ms) / 220.0, 0.0, 1.0);
        if (p >= 1.0) {
            ov->flip_anim_active = false;
        } else {
            double e = p < 0.5 ? 4.0 * p * p * p : 1.0 - std::pow(-2.0 * p + 2.0, 3.0) / 2.0;
            flip_sx = ov->flip_from_sx + (ov->flip_to_sx - ov->flip_from_sx) * e;
            flip_sy = 1.0 - 0.06 * std::sin(p * 3.14159265358979323846);
        }
    }

    out_alpha_mul = anim_alpha;

    if (ripple_p >= 0.0 && ripple_p < 1.0) {
        REAL max_r = (REAL)std::min(w, h) * 0.47f;
        double rp_ease = 1.0 - std::pow(1.0 - ripple_p, 2.5);
        REAL rr = max_r * (REAL)(0.28 + 0.72 * rp_ease);
        BYTE ra = (BYTE)std::clamp((int)std::lround(ripple_strength * (1.0 - ripple_p) * 255.0), 0, 255);
        Color rc = g_is_light ? Color(ra, 232, 93, 159) : Color(ra, 255, 118, 184);
        Pen rpen(rc, (REAL)(2.0 * (1.0 - ripple_p) + 0.8));
        if (ov->anim_mode == OV_ANIM_REPLACE_IN) {
            SolidBrush gb(Color((BYTE)(ra / 3), 255, 118, 184));
            g.FillEllipse(&gb, (REAL)w * 0.5f - rr, (REAL)h * 0.5f - rr, rr * 2.0f, rr * 2.0f);
        }
        g.DrawEllipse(&rpen, (REAL)w * 0.5f - rr, (REAL)h * 0.5f - rr, rr * 2.0f, rr * 2.0f);
    }

    double draw_sx = anim_scale * flip_sx;
    double draw_sy = anim_scale * flip_sy;
    if (std::fabs(draw_sx) > 0.015 && std::fabs(draw_sy) > 0.015 && anim_alpha > 0.01) {
        GraphicsState st = g.Save();
        g.TranslateTransform((REAL)w * 0.5f, (REAL)h * 0.5f + (REAL)anim_dy);
        if (std::fabs(anim_rot_deg) > 0.05) g.RotateTransform((REAL)anim_rot_deg);
        g.ScaleTransform((REAL)draw_sx, (REAL)draw_sy);
        g.DrawImage(ov->asset->img.get(), RectF(-(REAL)w * 0.5f, -(REAL)h * 0.5f, (REAL)w, (REAL)h));
        g.Restore(st);
    }
}

static void render_overlay(OverlayItem *ov, bool update_zorder) {
    if (!ov || !ov->hwnd || !ov->asset || !ov->asset->img) return;
    if (!ov->visible || G.all_hidden) {
        ov->internal_zorder = true;
        ShowWindow(ov->hwnd, SW_HIDE);
        ov->internal_zorder = false;
        return;
    }
    overlay_compute_size(ov);
    int w = ov->surf_w, h = ov->surf_h;

    HDC hdcScreen = GetDC(nullptr);
    if (!ov->ensure_dib(hdcScreen, w, h)) {
        ReleaseDC(nullptr, hdcScreen);
        return;
    }

    double alpha_mul = 1.0;
    memset(ov->buf_bits, 0, (size_t)w * (size_t)h * 4);
    {
        Graphics g(ov->buf_dc);
        draw_overlay_frame_gdiplus(g, ov, w, h, alpha_mul);
    }

    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = (BYTE)std::clamp((int)std::lround(ov->opacity * alpha_mul * 255.0), 0, 255);
    bf.AlphaFormat = AC_SRC_ALPHA;

    POINT ptSrc{0, 0};
    POINT ptDst{ov->x, ov->y};
    SIZE  sz{w, h};
    if (!UpdateLayeredWindow(ov->hwnd, hdcScreen, &ptDst, &sz, ov->buf_dc, &ptSrc, 0, &bf, ULW_ALPHA)) {
        ov->free_dib();
        if (ov->ensure_dib(hdcScreen, w, h)) {
            memset(ov->buf_bits, 0, (size_t)w * (size_t)h * 4);
            Graphics g2(ov->buf_dc);
            draw_overlay_frame_gdiplus(g2, ov, w, h, alpha_mul);
            bf.SourceConstantAlpha = (BYTE)std::clamp((int)std::lround(ov->opacity * alpha_mul * 255.0), 0, 255);
            UpdateLayeredWindow(ov->hwnd, hdcScreen, &ptDst, &sz, ov->buf_dc, &ptSrc, 0, &bf, ULW_ALPHA);
        }
    }
    ReleaseDC(nullptr, hdcScreen);

    if (update_zorder || !IsWindowVisible(ov->hwnd)) {
        apply_overlay_layer(ov);
    }
}

static void schedule_overlay_timer(OverlayItem *ov) {
    if (!ov || !ov->hwnd) return;
    if (ov->timer_id) { KillTimer(ov->hwnd, ov->timer_id); ov->timer_id = 0; }
    if (ov->removing || !ov->visible || G.all_hidden || ov->paused || G.all_paused || G.idle_paused || !ov->asset || ov->asset->frame_count < 2)
        return;
    double spd = std::clamp(ov->speed, 0.25, 3.0);
    UINT delay = (UINT)std::clamp((double)ov->asset->current_delay() / spd, 20.0, 5000.0);
    ov->timer_id = SetTimer(ov->hwnd, 1, delay, nullptr);
}

static void center_overlay(OverlayItem *ov) {
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    ov->x = std::max(0, (sw - ov->surf_w) / 2);
    ov->y = std::max(0, (sh - ov->surf_h) / 2);
    render_overlay(ov, false);
    schedule_save();
}

// ---- Atomic Persistence ----
static void save_config() {
    std::wstring tmp_path = G.config_path + L".tmp." + std::to_wstring(GetCurrentProcessId());
    FILE *fp = _wfopen(tmp_path.c_str(), L"wb");
    if (!fp) return;
    std::ostringstream o;
    o << "{\n  \"settings\": {\n"
      << "    \"tray_enabled\": "    << (G.settings.tray_enabled ? "true" : "false") << ",\n"
      << "    \"start_minimized\": " << (G.settings.start_minimized ? "true" : "false") << ",\n"
      << "    \"always_on_top\": "   << (G.settings.always_on_top ? "true" : "false") << ",\n"
      << "    \"idle_mode\": "       << (G.settings.idle_mode ? "true" : "false") << ",\n"
      << "    \"lock_new_gifs\": "   << (G.settings.lock_new_gifs ? "true" : "false") << ",\n"
      << "    \"restore_session\": " << (G.settings.restore_session ? "true" : "false") << ",\n"
      << "    \"auto_update\": "     << (G.settings.auto_update ? "true" : "false") << ",\n"
      << "    \"scroll_resize\": "   << (G.settings.scroll_resize ? "true" : "false") << ",\n"
      << "    \"autostart\": "       << (G.settings.autostart ? "true" : "false") << ",\n"
      << "    \"default_scale\": "   << (std::isfinite(G.settings.default_scale) ? G.settings.default_scale : 1.0) << ",\n"
      << "    \"default_opacity\": " << (std::isfinite(G.settings.default_opacity) ? G.settings.default_opacity : 1.0) << ",\n"
      << "    \"default_speed\": "   << (std::isfinite(G.settings.default_speed) ? G.settings.default_speed : 1.0) << ",\n"
      << "    \"theme\": "           << (int)G.settings.theme << ",\n"
      << "    \"lang\": "            << json_escape(g_lang_codes[G.settings.lang]) << "\n"
      << "  },\n  \"overlays\": [";
    size_t written = 0;
    for (size_t i = 0; i < G.overlays.size(); i++) {
        auto &ov = G.overlays[i];
        if (!ov || ov->removing) continue;
        o << (written > 0 ? ",\n" : "\n") << "    {\n"
          << "      \"id\": "      << json_escape(ov->id) << ",\n"
          << "      \"name\": "    << json_escape(wide_to_utf8(ov->name)) << ",\n"
          << "      \"path\": "    << json_escape(wide_to_utf8(ov->path)) << ",\n"
          << "      \"source\": "  << json_escape(ov->source) << ",\n"
          << "      \"x\": "       << ov->x << ",\n"
          << "      \"y\": "       << ov->y << ",\n"
          << "      \"scale\": "   << ov->scale << ",\n"
          << "      \"opacity\": " << ov->opacity << ",\n"
          << "      \"speed\": "   << ov->speed << ",\n"
          << "      \"paused\": "  << (ov->paused ? "true" : "false") << ",\n"
          << "      \"locked\": "  << (ov->locked ? "true" : "false") << ",\n"
          << "      \"visible\": " << (ov->visible ? "true" : "false") << ",\n"
          << "      \"flip_x\": "  << (ov->flip_x ? "true" : "false") << "\n"
          << "    }";
        written++;
    }
    o << (written == 0 ? "]\n}\n" : "\n  ]\n}\n");
    std::string s = o.str();
    bool ok = (fwrite(s.data(), 1, s.size(), fp) == s.size()) && (fflush(fp) == 0);
    HANDLE fh = (HANDLE)_get_osfhandle(_fileno(fp));
    if (ok && fh != INVALID_HANDLE_VALUE) FlushFileBuffers(fh);
    if (fclose(fp) != 0) ok = false;
    if (ok) {
        if (!MoveFileExW(tmp_path.c_str(), G.config_path.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(tmp_path.c_str());
        }
    } else {
        DeleteFileW(tmp_path.c_str());
    }
}

static void schedule_save() {
    if (G.launcher) SetTimer(G.launcher, TIMER_SAVE, 350, nullptr);
    else save_config();
}

static void load_config() {
    FILE *fp = _wfopen(G.config_path.c_str(), L"rb");
    if (!fp) return;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    if (sz <= 0 || sz > 2 * 1024 * 1024) { fclose(fp); return; }
    rewind(fp);
    std::string txt(sz, '\0');
    fread(&txt[0], 1, sz, fp);
    fclose(fp);

    size_t sp = txt.find("\"settings\"");
    if (sp != std::string::npos) {
        std::string so = txt.substr(sp);
        G.settings.tray_enabled    = json_extract_bool(so, "tray_enabled", true);
        G.settings.start_minimized = json_extract_bool(so, "start_minimized", false);
        G.settings.always_on_top   = json_extract_bool(so, "always_on_top", true);
        G.settings.idle_mode       = json_extract_bool(so, "idle_mode", false);
        G.settings.lock_new_gifs   = json_extract_bool(so, "lock_new_gifs", false);
        G.settings.restore_session = json_extract_bool(so, "restore_session", true);
        G.settings.auto_update     = json_extract_bool(so, "auto_update", false);
        G.settings.scroll_resize   = json_extract_bool(so, "scroll_resize", true);
        G.settings.default_scale   = std::clamp(json_extract_num(so, "default_scale", 1.0), 0.2, 3.5);
        G.settings.default_opacity = std::clamp(json_extract_num(so, "default_opacity", 1.0), 0.15, 1.0);
        G.settings.default_speed   = std::clamp(json_extract_num(so, "default_speed", 1.0), 0.25, 3.0);
        G.settings.theme           = (AppTheme)std::clamp((int)json_extract_num(so, "theme", 0), 0, 2);
        std::string lcode;
        if (json_extract_str(so, "lang", lcode)) {
            G.settings.lang = i18n_lang_from_code(lcode.c_str());
        }
    }
    // Always sync autostart toggle with the actual Windows Registry Run key
    G.settings.autostart = is_autostart_enabled();

    if (G.settings.restore_session) {
        size_t op = txt.find("\"overlays\"");
        if (op != std::string::npos) {
            size_t arr = txt.find('[', op);
            if (arr != std::string::npos) {
                for (const auto &obj : json_split_objects(txt, arr)) {
                    std::string p8, n8, src, id;
                    if (!json_extract_str(obj, "path", p8)) continue;
                    std::wstring wp = utf8_to_wide(p8);
                    if (!file_exists_w(wp)) continue;
                    json_extract_str(obj, "name", n8);
                    json_extract_str(obj, "source", src);
                    json_extract_str(obj, "id", id);
                    OverlayItem *ov = add_overlay(wp, utf8_to_wide(n8), src, id);
                    if (!ov) continue;
                    ov->x = (int)json_extract_num(obj, "x", ov->x);
                    ov->y = (int)json_extract_num(obj, "y", ov->y);
                    ov->scale   = std::clamp(json_extract_num(obj, "scale", ov->scale), 0.15, 3.5);
                    ov->opacity = std::clamp(json_extract_num(obj, "opacity", ov->opacity), 0.15, 1.0);
                    ov->speed   = std::clamp(json_extract_num(obj, "speed", ov->speed), 0.25, 3.0);
                    ov->paused  = json_extract_bool(obj, "paused", false);
                    ov->locked  = json_extract_bool(obj, "locked", false);
                    ov->visible = json_extract_bool(obj, "visible", true);
                    ov->flip_x  = json_extract_bool(obj, "flip_x", false);
                    overlay_compute_size(ov);
                }
            }
        }
    }
}

static bool is_autostart_enabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                      0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) return false;
    wchar_t val[MAX_PATH * 2]{};
    DWORD sz = sizeof(val), type = 0;
    LONG r = RegQueryValueExW(hKey, L"gifanima", nullptr, &type, (BYTE *)val, &sz);
    RegCloseKey(hKey);
    return r == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && val[0] != L'\0';
}

static void apply_autostart(bool enable) {
    HKEY hKey = nullptr;
    LONG r = RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
                             0, nullptr, 0, KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &hKey, nullptr);
    if (r != ERROR_SUCCESS) {
        show_toast(L"Erro ao acessar registro de inicialização");
        return;
    }
    if (enable) {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr, exe, MAX_PATH);
        std::wstring val = L"\"" + std::wstring(exe) + L"\" --minimized";
        LONG wr = RegSetValueExW(hKey, L"gifanima", 0, REG_SZ, (const BYTE *)val.c_str(),
                                 (DWORD)((val.size() + 1) * sizeof(wchar_t)));
        show_toast(wr == ERROR_SUCCESS ? L"Início com o Windows ativado" : L"Falha ao salvar autostart");
    } else {
        RegDeleteValueW(hKey, L"gifanima");
        show_toast(L"Início com o Windows desativado");
    }
    RegCloseKey(hKey);
}

// ---- System Tray ----
static void update_tray(bool enable) {
    if (!G.launcher) return;
    if (enable && !G.tray_added) {
        memset(&G.nid, 0, sizeof(G.nid));
        G.nid.cbSize = sizeof(G.nid);
        G.nid.hWnd = G.launcher;
        G.nid.uID = 1;
        G.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
        G.nid.uCallbackMessage = WM_TRAYICON;
        G.nid.hIcon = G.hIconTray ? G.hIconTray : (G.hIconSm ? G.hIconSm : G.hIcon);
        wcscpy_s(G.nid.szTip, L"gifanima");
        Shell_NotifyIconW(NIM_ADD, &G.nid);
        G.tray_added = true;
    } else if (!enable && G.tray_added) {
        Shell_NotifyIconW(NIM_DELETE, &G.nid);
        G.tray_added = false;
    }
}

// ---- File Chooser Dialog ----
static void open_local_gif_dialog(const std::string &replace_id = "") {
    wchar_t file[MAX_PATH * 2]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = (G.launcher && IsWindowVisible(G.launcher)) ? G.launcher : nullptr;
    ofn.lpstrFilter = L"GIFs Animados (*.gif)\0*.gif\0\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH * 2;
    std::wstring dlg_title = TW(replace_id.empty() ? STR_DLG_OPEN_TITLE : STR_DLG_REPLACE_TITLE);
    ofn.lpstrTitle = dlg_title.c_str();
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (!GetOpenFileNameW(&ofn)) return;

    std::wstring src = file;
    if (!is_animated_gif_file(src)) {
        show_toast(TW(STR_TOAST_STATIC_IGNORED));
        return;
    }
    std::wstring lib_path;
    if (!copy_to_library(src, L"", lib_path)) lib_path = src;

    if (!replace_id.empty()) {
        OverlayItem *ov = find_overlay(replace_id);
        if (ov) replace_overlay_file(ov, lib_path, L"", "local");
    } else {
        OverlayItem *ov = add_overlay(lib_path, L"", "local");
        if (ov) {
            create_overlay_window(ov);
            if (G.launcher && IsWindowVisible(G.launcher) && G.tab == TAB_ACTIVE) request_active_thumb(ov);
            schedule_save();
            show_toast(TW(STR_TOAST_ADDED));
        }
    }
    G.library_loaded = false;
    refresh_cardview();
}

// ---- Context Menu IDs ----
enum {
    MC_PAUSE = 101,
    MC_LOCK,
    MC_SIZE_SLIDER,
    MC_OPACITY_SLIDER,
    MC_SIZE_RESET,
    MC_SPD_05, MC_SPD_10, MC_SPD_15, MC_SPD_20,
    MC_FLIP,
    MC_CENTER,
    MC_REP_LOCAL,
    MC_REP_ONLINE,
    MC_OPEN_LAUNCHER,
    MC_REMOVE,
    MT_OPEN = 201,
    MT_PAUSE_ALL,
    MT_HIDE_ALL,
    MT_ON_TOP,
    MT_CENTER_ALL,
    MT_QUIT
};

// ---- Modern Dark Custom Right-Click Mini Settings Panel ----
enum CtxAct {
    CA_NONE = 0,
    CA_PAUSE,
    CA_LOCK,
    CA_ONTOP,
    CA_SCALE_SLIDER,
    CA_SCALE_RESET,
    CA_OPACITY_SLIDER,
    CA_SPEED,
    CA_FLIP,
    CA_CENTER,
    CA_REP_LOCAL,
    CA_REP_ONLINE,
    CA_OPEN_LAUNCHER,
    CA_REMOVE
};

static void ctx_round_path(GraphicsPath &p, REAL x, REAL y, REAL w, REAL h, REAL r) {
    REAL d = r * 2.0f;
    p.Reset();
    p.AddArc(x, y, d, d, 180.0f, 90.0f);
    p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    p.CloseFigure();
}

static void ctx_fill_round(Graphics &g, REAL x, REAL y, REAL w, REAL h, REAL r, Color c) {
    GraphicsPath p;
    ctx_round_path(p, x, y, w, h, r);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

static void ctx_stroke_round(Graphics &g, REAL x, REAL y, REAL w, REAL h, REAL r, Color c, REAL lw = 1.0f) {
    GraphicsPath p;
    ctx_round_path(p, x, y, w, h, r);
    Pen pen(c, lw);
    g.DrawPath(&pen, &p);
}

static void ctx_draw_icon(Graphics &g, int act, REAL cx, REAL cy, Color col, bool active) {
    Pen pen(col, 1.35f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    SolidBrush br(col);

    switch (act) {
        case CA_PAUSE:
            if (active) {
                PointF pts[3] = {
                    {cx - 3.2f, cy - 4.5f},
                    {cx + 4.4f, cy},
                    {cx - 3.2f, cy + 4.5f}
                };
                g.FillPolygon(&br, pts, 3);
            } else {
                ctx_fill_round(g, cx - 3.6f, cy - 4.5f, 2.4f, 9.0f, 1.0f, col);
                ctx_fill_round(g, cx + 1.2f, cy - 4.5f, 2.4f, 9.0f, 1.0f, col);
            }
            break;
        case CA_LOCK:
            ctx_stroke_round(g, cx - 4.2f, cy - 0.5f, 8.4f, 5.8f, 1.4f, col, 1.35f);
            if (active) {
                g.DrawArc(&pen, cx - 2.6f, cy - 4.9f, 5.2f, 5.2f, 180.0f, 180.0f);
                g.DrawLine(&pen, cx - 2.6f, cy - 2.3f, cx - 2.6f, cy - 0.5f);
                g.DrawLine(&pen, cx + 2.6f, cy - 2.3f, cx + 2.6f, cy - 0.5f);
            } else {
                g.DrawArc(&pen, cx - 2.2f, cy - 5.2f, 5.2f, 5.2f, 180.0f, 148.0f);
                g.DrawLine(&pen, cx - 2.2f, cy - 2.6f, cx - 2.2f, cy - 0.5f);
            }
            break;
        case CA_ONTOP: {
            PointF top[4] = {
                {cx, cy - 4.8f},
                {cx + 5.2f, cy - 2.1f},
                {cx, cy + 0.6f},
                {cx - 5.2f, cy - 2.1f}
            };
            if (active) g.FillPolygon(&br, top, 4);
            g.DrawPolygon(&pen, top, 4);
            PointF bot[3] = {
                {cx - 5.2f, cy + 1.3f},
                {cx, cy + 4.0f},
                {cx + 5.2f, cy + 1.3f}
            };
            g.DrawLines(&pen, bot, 3);
            break;
        }
        case CA_FLIP: {
            g.DrawLine(&pen, cx, cy - 5.2f, cx, cy + 5.2f);
            PointF ltri[3] = {{cx - 2.0f, cy - 3.6f}, {cx - 5.4f, cy}, {cx - 2.0f, cy + 3.6f}};
            PointF rtri[3] = {{cx + 2.0f, cy - 3.6f}, {cx + 5.4f, cy}, {cx + 2.0f, cy + 3.6f}};
            g.DrawPolygon(&pen, ltri, 3);
            if (active) g.FillPolygon(&br, rtri, 3);
            g.DrawPolygon(&pen, rtri, 3);
            break;
        }
        case CA_CENTER:
            g.DrawEllipse(&pen, cx - 4.2f, cy - 4.2f, 8.4f, 8.4f);
            g.DrawLine(&pen, cx - 6.0f, cy, cx - 3.2f, cy);
            g.DrawLine(&pen, cx + 3.2f, cy, cx + 6.0f, cy);
            g.DrawLine(&pen, cx, cy - 6.0f, cx, cy - 3.2f);
            g.DrawLine(&pen, cx, cy + 3.2f, cx, cy + 6.0f);
            break;
        case CA_REP_LOCAL: {
            PointF fld[6] = {
                {cx - 5.2f, cy - 3.5f},
                {cx - 1.5f, cy - 3.5f},
                {cx - 0.1f, cy - 2.0f},
                {cx + 5.2f, cy - 2.0f},
                {cx + 5.2f, cy + 4.2f},
                {cx - 5.2f, cy + 4.2f}
            };
            g.DrawPolygon(&pen, fld, 6);
            break;
        }
        case CA_REP_ONLINE:
            g.DrawEllipse(&pen, cx - 5.0f, cy - 5.0f, 10.0f, 10.0f);
            g.DrawEllipse(&pen, cx - 2.4f, cy - 5.0f, 4.8f, 10.0f);
            g.DrawLine(&pen, cx - 4.9f, cy, cx + 4.9f, cy);
            break;
        case CA_OPEN_LAUNCHER:
            ctx_stroke_round(g, cx - 5.0f, cy - 4.4f, 10.0f, 8.8f, 2.0f, col, 1.35f);
            g.DrawLine(&pen, cx - 5.0f, cy - 1.4f, cx + 5.0f, cy - 1.4f);
            break;
        case CA_REMOVE:
            g.DrawLine(&pen, cx - 4.8f, cy - 3.2f, cx + 4.8f, cy - 3.2f);
            g.DrawLine(&pen, cx - 2.0f, cy - 3.2f, cx - 1.6f, cy - 5.0f);
            g.DrawLine(&pen, cx - 1.6f, cy - 5.0f, cx + 1.6f, cy - 5.0f);
            g.DrawLine(&pen, cx + 1.6f, cy - 5.0f, cx + 2.0f, cy - 3.2f);
            g.DrawLine(&pen, cx - 3.6f, cy - 3.0f, cx - 3.0f, cy + 4.6f);
            g.DrawLine(&pen, cx - 3.0f, cy + 4.6f, cx + 3.0f, cy + 4.6f);
            g.DrawLine(&pen, cx + 3.0f, cy + 4.6f, cx + 3.6f, cy - 3.0f);
            g.DrawLine(&pen, cx - 1.2f, cy - 0.8f, cx - 1.0f, cy + 2.6f);
            g.DrawLine(&pen, cx + 1.2f, cy - 0.8f, cx + 1.0f, cy + 2.6f);
            break;
        default: break;
    }
}

static double ctx_speed_pill_idx(double spd) {
    if (spd < 0.75) return 0.0;
    if (spd < 1.25) return 1.0;
    if (spd < 1.75) return 2.0;
    return 3.0;
}

static Color ctx_lerp_color(Color a, Color b, double t) {
    t = std::clamp(t, 0.0, 1.0);
    auto lerp = [t](BYTE x, BYTE y) -> BYTE {
        return (BYTE)std::clamp((int)std::lround(x + (y - x) * t), 0, 255);
    };
    return Color(lerp(a.GetA(), b.GetA()), lerp(a.GetR(), b.GetR()),
                 lerp(a.GetG(), b.GetG()), lerp(a.GetB(), b.GetB()));
}

static void ctx_build_layout(OverlayItem *ov) {
    auto &m = G.ctx_menu;
    m.hits.clear();
    m.width = 258;
    const int pad = 13;
    const int cw = m.width - pad * 2; // 232

    // Header live scale reset pill
    m.hits.push_back({{m.width - pad - 50, 12, m.width - pad, 33}, CA_SCALE_RESET, 1.0, L"100%", false, false});

    // Quick-action icon dock (Lock only in Overlay / always_on_top mode)
    int y = 49;
    int gap = 6;
    bool show_lock = G.settings.always_on_top;
    int n_tiles = show_lock ? 4 : 3;
    int tw = (cw - gap * (n_tiles - 1)) / n_tiles;
    int th = 46;
    int tx = pad;
    m.hits.push_back({{tx, y, tx + tw, y + th}, CA_PAUSE, 0,
                      TW(ov->paused ? STR_CTX_PLAY : STR_CTX_PAUSE), false, ov->paused});
    tx += tw + gap;
    if (show_lock) {
        m.hits.push_back({{tx, y, tx + tw, y + th}, CA_LOCK, 0,
                          TW(ov->locked ? STR_CTX_LOCKED : STR_CTX_LOCK), false, ov->locked});
        tx += tw + gap;
    }
    m.hits.push_back({{tx, y, tx + tw, y + th}, CA_ONTOP, 0,
                      TW(G.settings.always_on_top ? STR_CTX_TOP : STR_CTX_BOTTOM), false, G.settings.always_on_top});
    tx += tw + gap;
    m.hits.push_back({{tx, y, tx + tw, y + th}, CA_FLIP, 0,
                      TW(STR_CTX_FLIP), false, ov->flip_x});
    y += th + 16;

    // Slim Size Slider
    y += 14;
    m.hits.push_back({{pad, y, pad + cw, y + 20}, CA_SCALE_SLIDER, 0, TW(STR_CTX_SIZE), false, false});
    y += 24;

    // Slim Opacity Slider
    y += 14;
    m.hits.push_back({{pad, y, pad + cw, y + 20}, CA_OPACITY_SLIDER, 0, TW(STR_CTX_OPACITY), false, false});
    y += 24;

    // Segmented Speed Control
    y += 16;
    const wchar_t *spL[] = { L"0.5×", L"1×", L"1.5×", L"2×" };
    const double spV[]   = { 0.5, 1.0, 1.5, 2.0 };
    int sw = (cw - 6) / 4;
    for (int i = 0; i < 4; i++) {
        int bx = pad + 3 + i * sw;
        m.hits.push_back({{bx, y + 3, bx + sw, y + 25}, CA_SPEED, spV[i], spL[i], false, fabs(ov->speed - spV[i]) < 0.08});
    }
    m.speed_pill_tgt = ctx_speed_pill_idx(ov->speed);
    y += 36 + 8;

    // Minimalist action rows
    m.hits.push_back({{8, y, m.width - 8, y + 28}, CA_CENTER, 0, TW(STR_CTX_CENTER), false, false});
    y += 29;
    m.hits.push_back({{8, y, m.width - 8, y + 28}, CA_REP_LOCAL, 0, TW(STR_CTX_REP_LOCAL), false, false});
    y += 29;
    m.hits.push_back({{8, y, m.width - 8, y + 28}, CA_REP_ONLINE, 0, TW(STR_CTX_REP_ONLINE), false, false});
    y += 29;
    m.hits.push_back({{8, y, m.width - 8, y + 28}, CA_OPEN_LAUNCHER, 0, TW(STR_CTX_OPEN_LAUNCHER), false, false});
    y += 37;

    m.hits.push_back({{8, y, m.width - 8, y + 29}, CA_REMOVE, 0, TW(STR_CTX_REMOVE), true, false});
    y += 36;

    m.height = y;
    if (m.hover_t.size() != m.hits.size()) {
        m.hover_t.assign(m.hits.size(), 0.0);
        m.active_t.resize(m.hits.size(), 0.0);
        for (size_t i = 0; i < m.hits.size(); i++) m.active_t[i] = m.hits[i].active ? 1.0 : 0.0;
    }
}

static void ctx_draw_slider(Graphics &g, RECT rc, double norm, double halo_t) {
    norm = std::clamp(norm, 0.0, 1.0);
    halo_t = std::clamp(halo_t, 0.0, 1.0);
    REAL tx = (REAL)rc.left + 6.0f;
    REAL tw = (REAL)(rc.right - rc.left) - 12.0f;
    REAL cy = (REAL)(rc.top + rc.bottom) * 0.5f;

    ctx_fill_round(g, tx, cy - 2.2f, tw, 4.4f, 2.2f,
                   g_is_light ? Color(36, 61, 31, 46) : Color(33, 255, 255, 255));
    REAL fw = (REAL)(tw * norm);
    if (fw > 1.5f) {
        GraphicsPath fp;
        ctx_round_path(fp, tx, cy - 2.2f, fw, 4.4f, 2.2f);
        LinearGradientBrush lgb(PointF(tx, cy), PointF(tx + fw, cy),
                                g_is_light ? Color(255, 184, 41, 111) : Color(255, 232, 93, 159),
                                g_is_light ? Color(255, 232, 93, 159) : Color(255, 255, 118, 184));
        g.FillPath(&lgb, &fp);
    }
    REAL kx = tx + fw;
    if (halo_t > 0.01) {
        REAL hr = (REAL)(5.5 + 5.5 * halo_t);
        BYTE ha = (BYTE)std::clamp((int)std::lround((g_is_light ? 48.0 : 62.0) * halo_t), 0, 255);
        SolidBrush glow(g_is_light ? Color(ha, 184, 41, 111) : Color(ha, 255, 118, 184));
        g.FillEllipse(&glow, kx - hr, cy - hr, hr * 2.0f, hr * 2.0f);
    }
    REAL kr = (REAL)(5.5 + 1.0 * halo_t);
    SolidBrush kb(Color(255, 255, 255, 255));
    Pen kp(g_is_light ? Color(242, 184, 41, 111) : Color(242, 255, 118, 184), (REAL)(1.7 + 0.25 * halo_t));
    g.FillEllipse(&kb, kx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
    g.DrawEllipse(&kp, kx - kr, cy - kr, kr * 2.0f, kr * 2.0f);
}

static void ctx_render_layered(HWND hwnd);

static void ctx_ensure_anim_timer(HWND hwnd) {
    if (hwnd) SetTimer(hwnd, TIMER_CTX_ANIM, 16, nullptr);
}

static void ctx_apply_slider(int mx) {
    auto &m = G.ctx_menu;
    OverlayItem *ov = find_overlay(m.overlay_id);
    if (!ov) return;
    double pad = 19.0;
    double norm = std::clamp((mx - pad) / (double)(m.width - 38), 0.0, 1.0);
    if (m.drag_slider == 0) {
        ov->scale = 0.15 + norm * (3.5 - 0.15);
        render_overlay(ov, false);
    } else if (m.drag_slider == 1) {
        ov->opacity = 0.15 + norm * (1.0 - 0.15);
        render_overlay(ov, false);
    }
    schedule_save();
    if (m.hwnd) ctx_render_layered(m.hwnd);
}

static void ctx_render_layered(HWND hwnd) {
    auto &m = G.ctx_menu;
    if (!hwnd) return;
    int W = m.width, H = m.height;
    if (W <= 0 || H <= 0) return;

    HDC hdcScreen = GetDC(nullptr);
    HDC hdc = CreateCompatibleDC(hdcScreen);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void *bits = nullptr;
    HBITMAP hbm = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!hbm || !bits) { DeleteDC(hdc); ReleaseDC(nullptr, hdcScreen); return; }
    HGDIOBJ obm = SelectObject(hdc, hbm);
    memset(bits, 0, (size_t)W * (size_t)H * 4);

    const bool lt = g_is_light;
    double t = std::clamp(m.anim_t, 0.0, 1.0);
    double ease = m.closing ? (t * t) : (1.0 - std::pow(1.0 - t, 3.0));
    double sc = m.closing ? (0.96 + 0.04 * ease) : (0.94 + 0.06 * ease);

    {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);

        if (ease < 0.999) {
            g.TranslateTransform((REAL)W * 0.5f, (REAL)H * 0.5f);
            g.ScaleTransform((REAL)sc, (REAL)sc);
            g.TranslateTransform(-(REAL)W * 0.5f, -(REAL)H * 0.5f);
        }

        // Material 3 anti-aliased rounded surface with subtle inner top highlight
        Color surf = lt ? Color(248, 255, 248, 251) : Color(246, 19, 21, 30);
        Color bdr  = lt ? Color(32, 61, 23, 41)     : Color(30, 255, 255, 255);
        Color sepC = lt ? Color(24, 61, 31, 46)     : Color(18, 255, 255, 255);
        ctx_fill_round(g, 0.5f, 0.5f, (REAL)W - 1.0f, (REAL)H - 1.0f, 18.0f, surf);
        ctx_stroke_round(g, 0.5f, 0.5f, (REAL)W - 1.0f, (REAL)H - 1.0f, 18.0f, bdr, 1.0f);

        {
            LinearGradientBrush sheen(PointF(16.0f, 1.5f), PointF((REAL)W - 16.0f, 1.5f),
                                      Color(0, 255, 255, 255), Color(lt ? 140 : 28, 255, 255, 255));
            Color cs[3] = { Color(0, 255, 255, 255), Color(lt ? 140 : 28, 255, 255, 255), Color(0, 255, 255, 255) };
            REAL ps[3] = { 0.0f, 0.5f, 1.0f };
            sheen.SetInterpolationColors(cs, ps, 3);
            g.FillRectangle(&sheen, 18.0f, 1.2f, (REAL)W - 36.0f, 1.0f);
        }

        OverlayItem *ov = find_overlay(m.overlay_id);
        if (ov) {
            bool playing = (!ov->paused && !G.all_paused && !G.idle_paused);
            if (playing && !ov->locked) {
                double phase = std::fmod((double)(GetTickCount64() - m.open_ms) / 1400.0, 1.0);
                double pulse = 0.5 - 0.5 * std::cos(phase * 6.283185307179586);
                REAL pr = (REAL)(3.8 + 3.2 * pulse);
                BYTE pa = (BYTE)std::clamp((int)std::lround((lt ? 62.0 : 72.0) * (1.0 - pulse * 0.5)), 0, 255);
                SolidBrush pb(lt ? Color(pa, 184, 41, 111) : Color(pa, 255, 118, 184));
                g.FillEllipse(&pb, 17.5f - pr, 22.5f - pr, pr * 2.0f, pr * 2.0f);
            }
            Color dot = !playing ? Color(216, 140, 150, 173)
                      : ov->locked ? Color(242, 235, 148, 51)
                                   : (lt ? Color(242, 184, 41, 111) : Color(242, 255, 118, 184));
            SolidBrush db(dot);
            g.FillEllipse(&db, 14.4f, 19.4f, 6.2f, 6.2f);

            SolidBrush sepBr(sepC);
            g.FillRectangle(&sepBr, 13, 41, W - 26, 1);

            bool speed_bg_drawn = false;
            for (size_t i = 0; i < m.hits.size(); i++) {
                const auto &ht = m.hits[i];
                double hov_t = (i < m.hover_t.size()) ? m.hover_t[i] : 0.0;
                double act_t = (i < m.active_t.size()) ? m.active_t[i] : (ht.active ? 1.0 : 0.0);
                REAL rx = (REAL)ht.rc.left, ry = (REAL)ht.rc.top;
                REAL rw = (REAL)(ht.rc.right - ht.rc.left), rh = (REAL)(ht.rc.bottom - ht.rc.top);

                if (ht.act == CA_SCALE_RESET) {
                    bool modified = fabs(ov->scale - 1.0) > 0.02;
                    Color base = lt ? (modified ? Color(31, 184, 41, 111) : Color(15, 61, 25, 41))
                                    : (modified ? Color(33, 255, 118, 184) : Color(17, 255, 255, 255));
                    Color hcol = lt ? Color(56, 184, 41, 111) : Color(61, 255, 118, 184);
                    ctx_fill_round(g, rx, ry, rw, rh, 10.5f, ctx_lerp_color(base, hcol, hov_t));
                    continue;
                }
                if (ht.act == CA_PAUSE || ht.act == CA_LOCK || ht.act == CA_ONTOP || ht.act == CA_FLIP) {
                    Color inactBg = ctx_lerp_color(lt ? Color(9, 61, 25, 41) : Color(10, 255, 255, 255),
                                                   lt ? Color(22, 61, 25, 41) : Color(24, 255, 255, 255), hov_t);
                    Color actBg   = ctx_lerp_color(lt ? Color(33, 184, 41, 111) : Color(36, 255, 118, 184),
                                                   lt ? Color(52, 184, 41, 111) : Color(56, 255, 118, 184), hov_t);
                    Color inactBd = ctx_lerp_color(lt ? Color(18, 61, 25, 41) : Color(17, 255, 255, 255),
                                                   lt ? Color(40, 61, 25, 41) : Color(40, 255, 255, 255), hov_t);
                    Color actBd   = lt ? Color(112, 184, 41, 111) : Color(112, 255, 118, 184);
                    ctx_fill_round(g, rx + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 12.5f, ctx_lerp_color(inactBg, actBg, act_t));
                    ctx_stroke_round(g, rx + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 12.5f, ctx_lerp_color(inactBd, actBd, act_t), 1.0f);
                    Color ic = ctx_lerp_color(
                        ctx_lerp_color(lt ? Color(245, 92, 71, 82) : Color(245, 194, 204, 222),
                                       lt ? Color(255, 31, 23, 28) : Color(255, 245, 247, 252), hov_t),
                        lt ? Color(255, 173, 36, 102) : Color(255, 255, 143, 199), act_t);
                    ctx_draw_icon(g, ht.act, rx + rw * 0.5f, ry + 16.0f, ic, ht.active);
                    if (ht.act == CA_FLIP) g.FillRectangle(&sepBr, 13, ht.rc.bottom + 8, W - 26, 1);
                    continue;
                }
                if (ht.act == CA_SCALE_SLIDER) {
                    ctx_draw_slider(g, ht.rc, (ov->scale - 0.15) / (3.5 - 0.15), m.slider_halo_t[0]);
                    continue;
                }
                if (ht.act == CA_OPACITY_SLIDER) {
                    ctx_draw_slider(g, ht.rc, (ov->opacity - 0.15) / (1.0 - 0.15), m.slider_halo_t[1]);
                    continue;
                }
                if (ht.act == CA_SPEED) {
                    if (!speed_bg_drawn) {
                        speed_bg_drawn = true;
                        ctx_fill_round(g, 12.5f, ry - 2.5f, (REAL)(W - 26) + 1.0f, 27.0f, 13.5f,
                                       lt ? Color(10, 61, 25, 41) : Color(10, 255, 255, 255));
                        ctx_stroke_round(g, 12.5f, ry - 2.5f, (REAL)(W - 26) + 1.0f, 27.0f, 13.5f,
                                         lt ? Color(20, 61, 25, 41) : Color(17, 255, 255, 255), 1.0f);
                        REAL pill_x = 16.0f + (REAL)(m.speed_pill_pos * (double)rw);
                        ctx_fill_round(g, pill_x + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 10.5f,
                                       lt ? Color(43, 184, 41, 111) : Color(48, 255, 118, 184));
                        ctx_stroke_round(g, pill_x + 0.5f, ry + 0.5f, rw - 1.0f, rh - 1.0f, 10.5f,
                                         lt ? Color(102, 184, 41, 111) : Color(107, 255, 118, 184), 1.0f);
                    }
                    if (!ht.active && hov_t > 0.02) {
                        BYTE ha = (BYTE)std::clamp((int)std::lround((lt ? 15.0 : 18.0) * hov_t), 0, 255);
                        ctx_fill_round(g, rx + 1.0f, ry + 1.0f, rw - 2.0f, rh - 2.0f, 10.0f,
                                       lt ? Color(ha, 61, 25, 41) : Color(ha, 255, 255, 255));
                    }
                    if (ht.val > 1.9) g.FillRectangle(&sepBr, 13, ht.rc.bottom + 7, W - 26, 1);
                    continue;
                }
                if (hov_t > 0.01) {
                    BYTE ha = (BYTE)std::clamp((int)std::lround((ht.destructive ? (lt ? 33.0 : 41.0) : (lt ? 18.0 : 19.0)) * hov_t), 0, 255);
                    Color bgc = ht.destructive
                        ? Color(ha, 230, 66, 82)
                        : (lt ? Color(ha, 61, 25, 41) : Color(ha, 255, 255, 255));
                    ctx_fill_round(g, rx, ry, rw, rh, 10.5f, bgc);
                }
                Color ic = ht.destructive
                    ? ctx_lerp_color(lt ? Color(224, 199, 41, 56) : Color(214, 250, 117, 122),
                                     lt ? Color(255, 199, 41, 56) : Color(255, 250, 117, 122), hov_t)
                    : ctx_lerp_color(lt ? Color(242, 97, 77, 87) : Color(242, 158, 168, 191),
                                     lt ? Color(255, 31, 20, 26) : Color(255, 250, 250, 252), hov_t);
                ctx_draw_icon(g, ht.act, rx + 16.0f, ry + rh * 0.5f, ic, false);
                if (ht.act == CA_OPEN_LAUNCHER) g.FillRectangle(&sepBr, 13, ht.rc.bottom + 4, W - 26, 1);
            }

            // GDI+ crisp anti-aliased text pass (preserves alpha channel & uses embedded PrivateFontCollection!)
            auto draw_str = [&](const std::wstring &s, RECT r, float pt, int style, Color col, StringAlignment ha) {
                FontFamily ff_custom(L"Plus Jakarta Sans", G.gdiplus_fonts.get());
                FontFamily ff_fallback(L"Segoe UI");
                const FontFamily *use_ff = ff_custom.IsAvailable() ? &ff_custom : &ff_fallback;
                Font fnt(use_ff, pt, style, UnitPixel);
                StringFormat sf;
                sf.SetAlignment(ha);
                sf.SetLineAlignment(StringAlignmentCenter);
                sf.SetTrimming(StringTrimmingEllipsisCharacter);
                sf.SetFormatFlags(StringFormatFlagsNoWrap);
                SolidBrush br(col);
                g.DrawString(s.c_str(), -1, &fnt, RectF((REAL)r.left, (REAL)r.top, (REAL)(r.right - r.left), (REAL)(r.bottom - r.top)), &sf, &br);
            };

            Color fgMain  = lt ? Color(250, 32, 26, 30)   : Color(250, 242, 245, 250);
            Color fgMuted = lt ? Color(242, 107, 87, 97)  : Color(235, 158, 168, 191);
            Color fgPink  = lt ? Color(255, 173, 36, 102) : Color(255, 255, 143, 199);

            draw_str(ov->name, {27, 10, W - 70, 35}, 12.5f, FontStyleBold, fgMain, StringAlignmentNear);

            for (size_t i = 0; i < m.hits.size(); i++) {
                const auto &ht = m.hits[i];
                double hov_t = (i < m.hover_t.size()) ? m.hover_t[i] : 0.0;
                double act_t = (i < m.active_t.size()) ? m.active_t[i] : (ht.active ? 1.0 : 0.0);
                if (ht.act == CA_SCALE_RESET) {
                    bool modified = fabs(ov->scale - 1.0) > 0.02;
                    std::wstring pct = std::to_wstring((int)std::lround(ov->scale * 100)) + L"%";
                    draw_str(pct, ht.rc, 10.5f, FontStyleBold,
                             ctx_lerp_color(modified ? fgPink : fgMuted, fgPink, hov_t), StringAlignmentCenter);
                    continue;
                }
                if (ht.act == CA_PAUSE || ht.act == CA_LOCK || ht.act == CA_ONTOP || ht.act == CA_FLIP) {
                    Color tc = ctx_lerp_color(ctx_lerp_color(fgMuted, fgMain, hov_t), fgPink, act_t);
                    draw_str(ht.label, {ht.rc.left, ht.rc.top + 26, ht.rc.right, ht.rc.bottom - 2}, 9.5f,
                             ht.active ? FontStyleBold : FontStyleRegular, tc, StringAlignmentCenter);
                    continue;
                }
                if (ht.act == CA_SCALE_SLIDER) {
                    draw_str(TW(STR_CTX_SIZE), {13, ht.rc.top - 15, 140, ht.rc.top}, 10.5f, FontStyleRegular, fgMuted, StringAlignmentNear);
                    std::wstring v = std::to_wstring((int)std::lround(ov->scale * 100)) + L"%";
                    draw_str(v, {W - 72, ht.rc.top - 15, W - 13, ht.rc.top}, 10.5f, FontStyleBold, fgMain, StringAlignmentFar);
                    continue;
                }
                if (ht.act == CA_OPACITY_SLIDER) {
                    draw_str(TW(STR_CTX_OPACITY), {13, ht.rc.top - 15, 140, ht.rc.top}, 10.5f, FontStyleRegular, fgMuted, StringAlignmentNear);
                    std::wstring v = std::to_wstring((int)std::lround(ov->opacity * 100)) + L"%";
                    draw_str(v, {W - 72, ht.rc.top - 15, W - 13, ht.rc.top}, 10.5f, FontStyleBold, fgMain, StringAlignmentFar);
                    continue;
                }
                if (ht.act == CA_SPEED) {
                    if (ht.val < 0.6) {
                        draw_str(TW(STR_CTX_SPEED), {13, ht.rc.top - 18, 140, ht.rc.top - 2}, 10.5f, FontStyleRegular, fgMuted, StringAlignmentNear);
                    }
                    Color tc = ctx_lerp_color(ctx_lerp_color(fgMuted, fgMain, hov_t), fgPink, act_t);
                    draw_str(ht.label, ht.rc, 10.5f, ht.active ? FontStyleBold : FontStyleRegular, tc, StringAlignmentCenter);
                    continue;
                }
                Color tc = ht.destructive
                    ? ctx_lerp_color(lt ? Color(230, 199, 41, 56) : Color(224, 250, 122, 128),
                                     lt ? Color(255, 199, 41, 56) : Color(255, 250, 122, 128), hov_t)
                    : ctx_lerp_color(lt ? Color(235, 36, 28, 33) : Color(245, 219, 224, 237), fgMain, hov_t);
                draw_str(ht.label, {ht.rc.left + 32, ht.rc.top, ht.rc.right - 8, ht.rc.bottom}, 12.0f, FontStyleRegular, tc, StringAlignmentNear);
            }
        }
    }

    // Premultiply alpha for UpdateLayeredWindow (AC_SRC_ALPHA)
    uint8_t *px = static_cast<uint8_t *>(bits);
    size_t cnt = (size_t)W * (size_t)H;
    for (size_t i = 0; i < cnt; i++) {
        uint32_t a = px[3];
        if (a < 255) {
            px[0] = (uint8_t)((px[0] * a + 127) / 255);
            px[1] = (uint8_t)((px[1] * a + 127) / 255);
            px[2] = (uint8_t)((px[2] * a + 127) / 255);
        }
        px += 4;
    }

    BLENDFUNCTION bf{};
    bf.BlendOp = AC_SRC_OVER;
    bf.SourceConstantAlpha = (BYTE)std::clamp((int)std::lround(ease * 255.0), 8, 255);
    bf.AlphaFormat = AC_SRC_ALPHA;
    POINT ptSrc{0, 0};
    RECT wr{}; GetWindowRect(hwnd, &wr);
    POINT ptDst{wr.left, wr.top + (m.closing ? 0 : (int)std::lround((1.0 - ease) * 6.0))};
    SIZE sz{W, H};
    UpdateLayeredWindow(hwnd, hdcScreen, &ptDst, &sz, hdc, &ptSrc, 0, &bf, ULW_ALPHA);

    SelectObject(hdc, obm);
    DeleteObject(hbm);
    DeleteDC(hdc);
    ReleaseDC(nullptr, hdcScreen);
}

static void ctx_start_close_animated(HWND hwnd) {
    auto &m = G.ctx_menu;
    if (!hwnd || m.closing) return;
    m.closing = true;
    m.drag_slider = -1;
    m.close_start_ms = GetTickCount64();
    m.last_anim_ms = m.close_start_ms;
    ctx_ensure_anim_timer(hwnd);
}

static LRESULT CALLBACK CtxMenuProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto &m = G.ctx_menu;
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wp == TIMER_CTX_ANIM) {
                ULONGLONG tnow = GetTickCount64();
                double dt = m.last_anim_ms > 0 ? std::clamp((double)(tnow - m.last_anim_ms) / 1000.0, 0.001, 0.05) : 0.016;
                m.last_anim_ms = tnow;
                if (m.closing) {
                    double p = std::clamp((double)(tnow - m.close_start_ms) / 100.0, 0.0, 1.0);
                    m.anim_t = 1.0 - p;
                    if (p >= 1.0) { DestroyWindow(hwnd); return 0; }
                    ctx_render_layered(hwnd);
                    return 0;
                }
                if (m.anim_t < 1.0) {
                    double p = (double)(tnow - m.anim_start_ms) / 165.0;
                    m.anim_t = std::clamp(p, 0.0, 1.0);
                }
                double k = 1.0 - std::exp(-dt * 18.0);
                double ks = 1.0 - std::exp(-dt * 16.0);
                for (size_t i = 0; i < m.hits.size(); i++) {
                    double ht_tgt = ((int)i == m.hover_idx) ? 1.0 : 0.0;
                    double ac_tgt = m.hits[i].active ? 1.0 : 0.0;
                    m.hover_t[i] += (ht_tgt - m.hover_t[i]) * k;
                    m.active_t[i] += (ac_tgt - m.active_t[i]) * k;
                    if (fabs(m.hover_t[i] - ht_tgt) <= 0.008) m.hover_t[i] = ht_tgt;
                    if (fabs(m.active_t[i] - ac_tgt) <= 0.008) m.active_t[i] = ac_tgt;
                }
                double h0 = (m.drag_slider == 0 || (m.hover_idx >= 0 && m.hits[m.hover_idx].act == CA_SCALE_SLIDER)) ? 1.0 : 0.0;
                double h1 = (m.drag_slider == 1 || (m.hover_idx >= 0 && m.hits[m.hover_idx].act == CA_OPACITY_SLIDER)) ? 1.0 : 0.0;
                m.slider_halo_t[0] += (h0 - m.slider_halo_t[0]) * k;
                m.slider_halo_t[1] += (h1 - m.slider_halo_t[1]) * k;
                if (fabs(m.slider_halo_t[0] - h0) <= 0.008) m.slider_halo_t[0] = h0;
                if (fabs(m.slider_halo_t[1] - h1) <= 0.008) m.slider_halo_t[1] = h1;
                m.speed_pill_pos += (m.speed_pill_tgt - m.speed_pill_pos) * ks;
                if (fabs(m.speed_pill_pos - m.speed_pill_tgt) <= 0.008) m.speed_pill_pos = m.speed_pill_tgt;
                ctx_render_layered(hwnd);
                return 0;
            }
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (m.closing) return 0;
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            if (m.drag_slider >= 0) {
                ctx_apply_slider(mx);
                return 0;
            }
            POINT pt{mx, my};
            int hov = -1;
            for (int i = 0; i < (int)m.hits.size(); i++) {
                if (PtInRect(&m.hits[i].rc, pt)) { hov = i; break; }
            }
            if (hov != m.hover_idx) {
                m.hover_idx = hov;
                ctx_ensure_anim_timer(hwnd);
                ctx_render_layered(hwnd);
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            if (m.closing) return 0;
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            OverlayItem *ov = find_overlay(m.overlay_id);
            if (!ov) { DestroyWindow(hwnd); return 0; }
            for (const auto &ht : m.hits) {
                if (!PtInRect(&ht.rc, pt)) continue;
                switch (ht.act) {
                    case CA_SCALE_SLIDER:
                        m.drag_slider = 0; SetCapture(hwnd); ctx_apply_slider(pt.x); return 0;
                    case CA_OPACITY_SLIDER:
                        m.drag_slider = 1; SetCapture(hwnd); ctx_apply_slider(pt.x); return 0;
                    case CA_SCALE_RESET:
                        ov->scale = 1.0; render_overlay(ov, false); schedule_save(); refresh_cardview();
                        ctx_render_layered(hwnd); return 0;
                    case CA_PAUSE:
                        ov->paused = !ov->paused; schedule_overlay_timer(ov); schedule_save(); refresh_cardview();
                        ctx_build_layout(ov); ctx_ensure_anim_timer(hwnd); ctx_render_layered(hwnd); return 0;
                    case CA_LOCK:
                        ov->locked = !ov->locked; schedule_save(); refresh_cardview();
                        ctx_build_layout(ov); ctx_ensure_anim_timer(hwnd); ctx_render_layered(hwnd); return 0;
                    case CA_ONTOP:
                        G.settings.always_on_top = !G.settings.always_on_top;
                        G.desktop_is_fg = is_desktop_window(GetForegroundWindow());
                        update_idle_state_win(GetForegroundWindow());
                        apply_all_overlay_layers(); save_config();
                        show_toast(TW(G.settings.always_on_top ? STR_TOAST_MODE_TOP : STR_TOAST_MODE_DESK));
                        refresh_cardview();
                        ctx_build_layout(ov); ctx_ensure_anim_timer(hwnd); ctx_render_layered(hwnd); return 0;
                    case CA_SPEED:
                        ov->speed = ht.val; schedule_overlay_timer(ov); schedule_save();
                        ctx_build_layout(ov); ctx_ensure_anim_timer(hwnd); ctx_render_layered(hwnd); return 0;
                    case CA_FLIP:
                        start_overlay_flip(ov); schedule_save();
                        ctx_build_layout(ov); ctx_ensure_anim_timer(hwnd); ctx_render_layered(hwnd); return 0;
                    case CA_CENTER:
                        center_overlay(ov); ctx_start_close_animated(hwnd); return 0;
                    case CA_REP_LOCAL: {
                        std::string id = ov->id;
                        DestroyWindow(hwnd);
                        open_local_gif_dialog(id);
                        return 0;
                    }
                    case CA_REP_ONLINE: {
                        G.replace_target_id = ov->id;
                        DestroyWindow(hwnd);
                        show_launcher();
                        switch_tab(TAB_ONLINE);
                        show_toast(TW(STR_TOAST_CHOOSE_ONLINE));
                        return 0;
                    }
                    case CA_OPEN_LAUNCHER:
                        DestroyWindow(hwnd); show_launcher(); return 0;
                    case CA_REMOVE: {
                        std::string id = ov->id;
                        DestroyWindow(hwnd);
                        remove_overlay(id);
                        return 0;
                    }
                    default: break;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (m.drag_slider >= 0) {
                m.drag_slider = -1;
                ReleaseCapture();
                refresh_cardview();
            }
            return 0;
        case WM_CAPTURECHANGED:
            m.drag_slider = -1;
            return 0;
        case WM_KILLFOCUS:
            ctx_start_close_animated(hwnd);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { ctx_start_close_animated(hwnd); return 0; }
            break;
        case WM_DESTROY:
            KillTimer(hwnd, TIMER_CTX_ANIM);
            m.hwnd = nullptr;
            m.closing = false;
            m.drag_slider = -1;
            m.hover_idx = -1;
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void show_overlay_context_menu(OverlayItem *ov, POINT pt) {
    if (!ov || ov->removing) return;
    if (G.ctx_menu.hwnd) DestroyWindow(G.ctx_menu.hwnd);
    auto &m = G.ctx_menu;
    m.overlay_id = ov->id;
    m.closing = false;
    m.hover_idx = -1;
    m.drag_slider = -1;
    m.anim_t = 0.0;
    ULONGLONG t = GetTickCount64();
    m.anim_start_ms = t;
    m.last_anim_ms = t;
    m.open_ms = t;
    m.hover_t.clear();
    m.slider_halo_t[0] = m.slider_halo_t[1] = 0.0;
    m.speed_pill_pos = ctx_speed_pill_idx(ov->speed);
    m.speed_pill_tgt = m.speed_pill_pos;
    ctx_build_layout(ov);

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    int x = std::clamp((int)pt.x, 8, std::max(8, sw - m.width - 8));
    int y = std::clamp((int)pt.y, 8, std::max(8, sh - m.height - 8));

    HWND hw = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, CLS_CTXMENU, L"",
                              WS_POPUP, x, y, m.width, m.height,
                              nullptr, nullptr, G.hInst, nullptr);
    m.hwnd = hw;
    ShowWindow(hw, SW_SHOW);
    SetForegroundWindow(hw);
    ctx_render_layered(hw);
    ctx_ensure_anim_timer(hw);
}

// ---- Overlay Window Proc (Win+D safe & true Desktop Layer enforcement) ----
static LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto *ov = reinterpret_cast<OverlayItem *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto *cs = reinterpret_cast<CREATESTRUCTW *>(lp);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)cs->lpCreateParams);
            return TRUE;
        }
        case WM_WINDOWPOSCHANGING: {
            if (ov && !ov->internal_zorder) {
                auto *pos = reinterpret_cast<WINDOWPOS *>(lp);
                // Prevent Win+D / OS shell from hiding visible overlays unexpectedly
                if (ov->visible && !G.all_hidden && (pos->flags & SWP_HIDEWINDOW)) {
                    pos->flags &= ~SWP_HIDEWINDOW;
                }
                if (!G.settings.always_on_top) {
                    // Desktop mode: never float above normal windows unless desktop itself is foreground
                    pos->flags &= ~SWP_NOZORDER;
                    pos->hwndInsertAfter = G.desktop_is_fg ? HWND_TOP : HWND_BOTTOM;
                } else {
                    pos->flags &= ~SWP_NOZORDER;
                    pos->hwndInsertAfter = HWND_TOPMOST;
                }
            }
            return 0;
        }
        case WM_TIMER:
            if (ov && wp == TIMER_OV_ANIM) {
                if (ov->removing && ov->anim_mode == OV_ANIM_DESPAWN) {
                    double p = (double)(GetTickCount64() - ov->anim_start_ms) / 190.0;
                    if (p >= 1.0) {
                        for (auto it = G.despawning.begin(); it != G.despawning.end(); ++it) {
                            if (it->get() == ov) {
                                std::unique_ptr<OverlayItem> done = std::move(*it);
                                G.despawning.erase(it);
                                destroy_overlay_wnd(done.get());
                                return 0;
                            }
                        }
                        destroy_overlay_wnd(ov);
                        return 0;
                    }
                    render_overlay(ov, false);
                    return 0;
                }
                render_overlay(ov, false);
                if (ov->anim_mode == OV_ANIM_NONE && !ov->flip_anim_active) {
                    stop_overlay_anim_timer(ov);
                }
                return 0;
            }
            if (ov && wp == 1 && !ov->removing && ov->asset && !ov->paused && !G.all_paused && !G.idle_paused && ov->visible && !G.all_hidden) {
                UINT next = ov->asset->next_frame();
                render_overlay(ov, false);
                double spd = std::clamp(ov->speed, 0.25, 3.0);
                UINT delay = (UINT)std::clamp((double)next / spd, 20.0, 5000.0);
                SetTimer(hwnd, 1, delay, nullptr);
            }
            return 0;
        case WM_SETCURSOR:
            if (ov && !ov->removing) {
                SetCursor(LoadCursorW(nullptr, ov->locked ? IDC_ARROW : (ov->dragging ? IDC_SIZEALL : IDC_HAND)));
                return TRUE;
            }
            break;
        case WM_LBUTTONDOWN:
            if (ov && !ov->removing && !ov->locked) {
                POINT pt; GetCursorPos(&pt);
                ov->dragging = true;
                ov->drag_off_x = pt.x - ov->x;
                ov->drag_off_y = pt.y - ov->y;
                SetCapture(hwnd);
            }
            return 0;
        case WM_MOUSEMOVE:
            if (ov && !ov->removing && ov->dragging && !ov->locked) {
                POINT pt; GetCursorPos(&pt);
                int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
                ov->x = std::clamp((int)pt.x - ov->drag_off_x, -ov->surf_w + 24, sw - 24);
                ov->y = std::clamp((int)pt.y - ov->drag_off_y, -ov->surf_h + 24, sh - 24);
                ov->internal_zorder = true;
                SetWindowPos(hwnd, nullptr, ov->x, ov->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                ov->internal_zorder = false;
            }
            return 0;
        case WM_LBUTTONUP:
            if (ov && ov->dragging) {
                ov->dragging = false;
                ReleaseCapture();
                save_config();
            }
            return 0;
        case WM_RBUTTONUP:
            if (ov && !ov->removing) {
                POINT pt; GetCursorPos(&pt);
                show_overlay_context_menu(ov, pt);
            }
            return 0;
        case WM_MOUSEWHEEL:
            if (ov && !ov->removing && !ov->locked && G.settings.scroll_resize) {
                short delta = GET_WHEEL_DELTA_WPARAM(wp);
                double f = delta > 0 ? 1.07 : (1.0 / 1.07);
                ov->scale = std::clamp(ov->scale * f, 0.15, 3.5);
                render_overlay(ov, false);
                schedule_save();
                refresh_cardview();
            }
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void create_overlay_window(OverlayItem *ov) {
    if (!ov || ov->hwnd) return;
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE |
               (G.settings.always_on_top ? WS_EX_TOPMOST : 0);
    ov->hwnd = CreateWindowExW(ex, CLS_OVERLAY, L"gifanima", WS_POPUP,
                               ov->x, ov->y, ov->surf_w, ov->surf_h,
                               nullptr, nullptr, G.hInst, ov);
    render_overlay(ov, true);
    schedule_overlay_timer(ov);
    if (ov->anim_mode != OV_ANIM_NONE || ov->flip_anim_active) {
        start_overlay_anim_timer(ov);
    }
}

// ---- Smooth Floating Slider Popup ----
static LRESULT CALLBACK SliderPopupProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto &sp = G.slider_popup;
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc; GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, G.brCard);
            HGDIOBJ op = SelectObject(hdc, G.penBorder);
            HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            RoundRect(hdc, 0, 0, rc.right, rc.bottom, 12, 12);
            SelectObject(hdc, op); SelectObject(hdc, ob);

            OverlayItem *ov = find_overlay(sp.overlay_id);
            double norm = 0.5;
            std::wstring lbl;
            if (ov) {
                if (sp.mode == 0) {
                    norm = (ov->scale - 0.15) / (3.5 - 0.15);
                    lbl = L"Tamanho: " + std::to_wstring((int)std::lround(ov->scale * 100)) + L"%";
                } else {
                    norm = (ov->opacity - 0.15) / (1.0 - 0.15);
                    lbl = L"Opacidade: " + std::to_wstring((int)std::lround(ov->opacity * 100)) + L"%";
                }
            }
            norm = std::clamp(norm, 0.0, 1.0);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, CLR_TEXT);
            SelectObject(hdc, G.fBold);
            RECT tr{16, 10, rc.right - 16, 30};
            DrawTextW(hdc, lbl.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE);

            int tx = 18, tw = rc.right - 36, ty = 44;
            RECT trkR{tx, ty - 3, tx + tw, ty + 3};
            FillRect(hdc, &trkR, G.brTrack);
            int fw = (int)(tw * norm);
            RECT hiR{tx, ty - 3, tx + fw, ty + 3};
            FillRect(hdc, &hiR, G.brAccent);
            HGDIOBJ ob2 = SelectObject(hdc, G.brAccentHi);
            HGDIOBJ op2 = SelectObject(hdc, G.penKnobBg);
            Ellipse(hdc, tx + fw - 8, ty - 8, tx + fw + 8, ty + 8);
            SelectObject(hdc, ob2); SelectObject(hdc, op2);

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_LBUTTONDOWN:
            sp.dragging = true;
            SetCapture(hwnd);
            // fall through
        case WM_MOUSEMOVE:
            if (sp.dragging) {
                RECT rc; GetClientRect(hwnd, &rc);
                int mx = GET_X_LPARAM(lp);
                double norm = std::clamp((mx - 18.0) / (double)(rc.right - 36), 0.0, 1.0);
                OverlayItem *ov = find_overlay(sp.overlay_id);
                if (ov) {
                    if (sp.mode == 0) ov->scale = 0.15 + norm * (3.5 - 0.15);
                    else ov->opacity = 0.15 + norm * (1.0 - 0.15);
                    render_overlay(ov, false);
                    schedule_save();
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (sp.dragging) {
                sp.dragging = false;
                ReleaseCapture();
                refresh_cardview();
            }
            return 0;
        case WM_KILLFOCUS:
            DestroyWindow(hwnd);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
            break;
        case WM_DESTROY:
            sp.hwnd = nullptr;
            sp.dragging = false;
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- Expanded Online Catalog (8 verified anime GIF sources!) ----
static std::vector<std::string> categories_for_src(OnlineSource src) {
    switch (src) {
        case SRC_SAFEBOORU: return {
            "Chibi Transparente", "Anime Transparente", "Miku Transparente", "Neko Transparente",
            "Sticker Animado", "Vtuber Transparente", "Bocchi Transparente", "Frieren Transparente",
            "Pixel Chibi", "Chibi GIF", "Chibi Dança", "Dança", "Comédia", "Ação", "Waifus", "Pixel Art",
            "Naruto", "Frieren", "Bocchi", "Dragon Ball", "One Piece", "Hololive", "Genshin", "Pokemon"
        };
        case SRC_DANBOORU: return {
            "GIF Transparente", "Chibi Transparente", "Anime Transparente",
            "Chibi GIF", "Dança", "Comédia", "Ação", "Waifus", "Frieren", "Hatsune Miku", "Bocchi", "Naruto", "Pixel Art"
        };
        case SRC_NEKOS: return {
            "dance", "happy", "laugh", "smile", "wave", "wink", "spin", "wag", "nya",
            "bonk", "facepalm", "smug", "pout", "tableflip", "yeet", "shrug",
            "punch", "kick", "shoot", "run",
            "pat", "blush", "hug", "cuddle", "sleep", "sip", "clap", "thumbsup", "shocked", "cry", "angry"
        };
        case SRC_OTAKUGIFS: return {
            "dance", "happy", "celebrate", "headbang", "yay",
            "laugh", "evillaugh", "facepalm", "smug", "shrug", "nosebleed", "sneeze",
            "punch", "slap", "nyah", "peek", "roll", "sing",
            "pat", "blush", "wave", "wink", "sleep", "hug", "love", "cheers", "clap", "shy", "woah"
        };
        case SRC_KAWAII: return {
            "dance", "happy", "laugh", "smile", "wave", "wink", "blush",
            "run", "punch", "shoot", "shrug", "clap", "coffee", "cry", "love", "hug", "pat", "poke"
        };
        case SRC_CHIBI: return {"Todos", "Chibi Rounded", "Chibi Pixel"};
        case SRC_PURRBOT: return {
            "dance", "hug", "pat", "blush", "cuddle", "cry", "smile",
            "kiss", "lick", "poke", "slap", "tickle", "bite", "feed",
            "comfy", "fluff", "lay", "tail"
        };
        case SRC_NEKOSLIFE: return {
            "hug", "pat", "cuddle", "kiss", "slap", "poke", "tickle", "smug", "baka", "feed"
        };
    }
    return {};
}

static std::string safebooru_tags(const std::string &cat, bool &is_preset) {
    is_preset = true;
    if (cat == "Chibi Transparente")   return "chibi+animated_gif+transparent_background";
    if (cat == "Anime Transparente")   return "1girl+animated_gif+transparent_background";
    if (cat == "Miku Transparente")    return "hatsune_miku+animated_gif+transparent_background";
    if (cat == "Neko Transparente")    return "cat_ears+animated_gif+transparent_background";
    if (cat == "Sticker Animado")      return "transparent_background+animated_gif+solo";
    if (cat == "Vtuber Transparente")  return "virtual_youtuber+animated_gif+transparent_background";
    if (cat == "Bocchi Transparente")  return "gotoh_hitori+animated_gif+transparent_background";
    if (cat == "Frieren Transparente") return "frieren+animated_gif+transparent_background";
    if (cat == "Pixel Chibi")          return "chibi+pixel_art+animated_gif";
    if (cat == "Chibi GIF")            return "chibi+animated_gif";
    if (cat == "Chibi Dança")          return "chibi+dance+animated_gif";
    if (cat == "Dança")                return "dance+animated_gif";
    if (cat == "Comédia")              return "comedy+animated_gif";
    if (cat == "Ação")                 return "fighting+animated_gif";
    if (cat == "Waifus")               return "1girl+animated_gif";
    if (cat == "Pixel Art")            return "pixel_art+animated_gif";
    if (cat == "Naruto")               return "naruto+animated_gif";
    if (cat == "Frieren")              return "frieren+animated_gif";
    if (cat == "Bocchi")               return "gotoh_hitori+animated_gif";
    if (cat == "Dragon Ball")          return "dragon_ball+animated_gif";
    if (cat == "One Piece")            return "one_piece+animated_gif";
    if (cat == "Hololive")             return "hololive+animated_gif";
    if (cat == "Genshin")              return "genshin_impact+animated_gif";
    if (cat == "Pokemon")              return "pokemon+animated_gif";
    is_preset = false;
    // Free search: DO NOT force transparent_background so characters like "naruto", "goku", etc. always return GIFs!
    return url_encode_tag(cat) + "+animated_gif";
}

static std::string danbooru_tags(const std::string &cat) {
    // Danbooru anonymous API limits queries to 2 tags (HTTP 422 otherwise); rating g/s is checked client-side.
    if (cat == "GIF Transparente")   return "animated_gif+transparent_background";
    if (cat == "Chibi Transparente") return "chibi+animated_gif";
    if (cat == "Anime Transparente") return "animated_gif+transparent_background";
    if (cat == "Chibi GIF")          return "chibi+animated_gif";
    if (cat == "Dança")              return "dance+animated_gif";
    if (cat == "Comédia")            return "comedy+animated_gif";
    if (cat == "Ação")               return "fighting+animated_gif";
    if (cat == "Waifus")             return "1girl+animated_gif";
    if (cat == "Frieren")            return "frieren+animated_gif";
    if (cat == "Hatsune Miku")       return "hatsune_miku+animated_gif";
    if (cat == "Bocchi")             return "gotoh_hitori+animated_gif";
    if (cat == "Naruto")             return "naruto+animated_gif";
    if (cat == "Pixel Art")          return "pixel_art+animated_gif";
    return url_encode_tag(cat) + "+animated_gif";
}

struct OnlineResult {
    uint64_t gen;
    std::vector<std::pair<std::string, std::string>> items;
    std::string source_name;
};

static std::string g_chibi_urls[][3] = {
    {"Hitori Startled", "Chibi Rounded", "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/hitori-startled.gif"},
    {"Ikuyo Cheer",     "Chibi Rounded", "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/ikuyo-cheer.gif"},
    {"Nijika Working",  "Chibi Rounded", "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/nijika-working.gif"},
    {"Ryo Thinking",    "Chibi Rounded", "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/ryo-thinking.gif"},
    {"Hitori Pixel",    "Chibi Pixel",   "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/hitori-startled.gif"},
    {"Ikuyo Pixel",     "Chibi Pixel",   "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/ikuyo-cheer.gif"},
    {"Nijika Pixel",    "Chibi Pixel",   "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/nijika-working.gif"},
    {"Ryo Pixel",       "Chibi Pixel",   "https://raw.githubusercontent.com/LofiSu/lofibot-design/main/docs/previews/pixel/ryo-thinking.gif"},
};

static void parse_safebooru_items(const std::string &body, const std::string &cat, std::vector<std::pair<std::string, std::string>> &items) {
    for (const auto &obj : json_split_objects(body)) {
        std::string fu;
        if (!json_extract_str(obj, "file_url", fu)) continue;
        std::string fl = lower_ascii(fu);
        if (fl.size() < 4 || fl.substr(fl.size() - 4) != ".gif") continue;
        int iw = (int)json_extract_num(obj, "width", 0);
        int ih = (int)json_extract_num(obj, "height", 0);
        if (iw > 1600 || ih > 1600) continue;
        int id = (int)json_extract_num(obj, "id", 0);
        items.push_back({cat + " #" + std::to_string(id), fu});
        if (items.size() >= 12) break;
    }
}

static void start_online_fetch(OnlineSource src, const std::string &cat, bool append) {
    uint64_t gen = ++G.online_gen;
    clear_pending_preview_jobs();
    G.online_src = src;
    G.online_cat = cat;
    if (!append) { G.online.clear(); G.online_page = 0; G.scroll_y = 0; }
    else G.online_page++;
    G.online_loading = true;
    layout_native_controls();
    refresh_cardview();

    if (src == SRC_CHIBI) {
        auto *r = new OnlineResult{gen, {}, "chibi"};
        for (auto &e : g_chibi_urls) {
            if (cat == "Todos" || cat == e[1]) r->items.push_back({e[0], e[2]});
        }
        PostMessageW(G.launcher, WM_APP_ONLINE_DONE, 0, (LPARAM)r);
        return;
    }

    int page = G.online_page;
    std::thread([gen, src, cat, page]() {
        auto *res = new OnlineResult{gen, {}, ""};
        std::vector<uint8_t> bytes;
        if (src == SRC_SAFEBOORU) {
            res->source_name = "safebooru";
            bool is_preset = false;
            std::string tags = safebooru_tags(cat, is_preset);
            std::string url = "https://safebooru.org/index.php?page=dapi&s=post&q=index&json=1&limit=40&pid=" +
                              std::to_string(page) + "&tags=" + tags;
            if (http_get_bytes(url, bytes)) {
                parse_safebooru_items(std::string(bytes.begin(), bytes.end()), cat, res->items);
            }
            // Autocomplete fallback when custom character search finds nothing
            if (!is_preset && res->items.empty() && page == 0) {
                std::vector<uint8_t> ac;
                std::string ac_url = "https://safebooru.org/autocomplete.php?q=" + url_encode_tag(cat);
                if (http_get_bytes(ac_url, ac)) {
                    std::string ac_body(ac.begin(), ac.end());
                    for (const auto &obj : json_split_objects(ac_body)) {
                        std::string val;
                        if (!json_extract_str(obj, "value", val) || val.empty()) continue;
                        std::string u2 = "https://safebooru.org/index.php?page=dapi&s=post&q=index&json=1&limit=40&pid=0&tags=" +
                                         url_encode_tag(val) + "+animated_gif";
                        if (http_get_bytes(u2, bytes)) {
                            parse_safebooru_items(std::string(bytes.begin(), bytes.end()), cat, res->items);
                            if (!res->items.empty()) break;
                        }
                    }
                }
            }
        } else if (src == SRC_DANBOORU) {
            res->source_name = "danbooru";
            std::string url = "https://danbooru.donmai.us/posts.json?limit=40&page=" +
                              std::to_string(page + 1) + "&tags=" + danbooru_tags(cat);
            if (http_get_bytes(url, bytes)) {
                std::string body(bytes.begin(), bytes.end());
                for (const auto &obj : json_split_objects(body)) {
                    std::string fu, fe, rt;
                    json_extract_str(obj, "rating", rt);
                    if (!rt.empty() && rt != "g" && rt != "s") continue;
                    if (!json_extract_str(obj, "file_ext", fe) || lower_ascii(fe) != "gif") continue;
                    if (!json_extract_str(obj, "file_url", fu)) continue;
                    int iw = (int)json_extract_num(obj, "image_width", 0);
                    int ih = (int)json_extract_num(obj, "image_height", 0);
                    if (iw > 1600 || ih > 1600) continue;
                    int id = (int)json_extract_num(obj, "id", 0);
                    res->items.push_back({cat + " #" + std::to_string(id), fu});
                    if (res->items.size() >= 12) break;
                }
            }
        } else if (src == SRC_NEKOS) {
            res->source_name = "nekos.best";
            std::string url = "https://nekos.best/api/v2/" + cat + "?amount=12";
            if (http_get_bytes(url, bytes)) {
                std::string body(bytes.begin(), bytes.end());
                size_t rp = body.find("\"results\"");
                if (rp != std::string::npos) {
                    for (const auto &obj : json_split_objects(body, rp)) {
                        std::string fu, an;
                        if (!json_extract_str(obj, "url", fu)) continue;
                        if (fu.size() < 4 || lower_ascii(fu.substr(fu.size() - 4)) != ".gif") continue;
                        json_extract_str(obj, "anime_name", an);
                        if (an.empty()) an = cat;
                        res->items.push_back({an, fu});
                    }
                }
            }
        } else if (src == SRC_OTAKUGIFS) {
            res->source_name = "otakugifs";
            std::set<std::string> seen;
            for (int i = 0; i < 8; i++) {
                if (G.quitting.load() || G.online_gen.load() != gen) break;
                std::vector<uint8_t> ob;
                if (http_get_bytes("https://api.otakugifs.xyz/gif?reaction=" + cat, ob)) {
                    std::string body(ob.begin(), ob.end());
                    std::string fu;
                    if (json_extract_str(body, "url", fu) && fu.size() > 4 &&
                        lower_ascii(fu.substr(fu.size() - 4)) == ".gif" && seen.insert(fu).second) {
                        res->items.push_back({cat + " #" + std::to_string(res->items.size() + 1), fu});
                    }
                }
            }
        } else if (src == SRC_KAWAII) {
            res->source_name = "kawaii.red";
            std::set<std::string> seen;
            for (int i = 0; i < 8; i++) {
                if (G.quitting.load() || G.online_gen.load() != gen) break;
                std::vector<uint8_t> ob;
                if (http_get_bytes("https://kawaii.red/api/gif/" + cat + "/token=anonymous", ob)) {
                    std::string body(ob.begin(), ob.end());
                    std::string fu;
                    if (json_extract_str(body, "response", fu) && fu.size() > 4 &&
                        lower_ascii(fu.substr(fu.size() - 4)) == ".gif" && seen.insert(fu).second) {
                        res->items.push_back({cat + " #" + std::to_string(res->items.size() + 1), fu});
                    }
                }
            }
        } else if (src == SRC_PURRBOT || src == SRC_NEKOSLIFE) {
            const bool is_pb = (src == SRC_PURRBOT);
            res->source_name = is_pb ? "purrbot" : "nekos.life";
            const char *jkey = is_pb ? "link" : "url";
            std::set<std::string> seen;
            for (int i = 0; i < 8; i++) {
                if (G.quitting.load() || G.online_gen.load() != gen) break;
                std::string api = is_pb
                    ? ("https://api.purrbot.site/v2/img/sfw/" + cat + "/gif")
                    : ("https://nekos.life/api/v2/img/" + cat);
                std::vector<uint8_t> ob;
                if (http_get_bytes(api, ob)) {
                    std::string body(ob.begin(), ob.end());
                    std::string fu;
                    if (json_extract_str(body, jkey, fu) && fu.size() > 4 &&
                        lower_ascii(fu.substr(fu.size() - 4)) == ".gif" && seen.insert(fu).second) {
                        res->items.push_back({cat + " #" + std::to_string(res->items.size() + 1), fu});
                    }
                }
            }
        }
        HWND tgt = G.launcher_atomic.load();
        if (!G.quitting.load() && G.online_gen.load() == gen && tgt) {
            PostMessageW(tgt, WM_APP_ONLINE_DONE, 0, (LPARAM)res);
        } else {
            delete res;
        }
    }).detach();
}

// ---- Truly async background library loader ----
struct LibLoadedItem {
    std::wstring path;
    std::wstring name;
    ThumbStrip *strip;
};

static void load_library_async() {
    uint64_t gen = ++G.lib_gen;
    G.library_loading = true;
    std::wstring lib_dir = G.library_dir;
    std::thread([gen, lib_dir]() {
        auto *list = new std::vector<LibLoadedItem>();
        WIN32_FIND_DATAW fd{};
        std::wstring pat = lib_dir + L"\\*.gif";
        HANDLE h = FindFirstFileW(pat.c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (G.quitting.load() || G.lib_gen.load() != gen) break;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                std::wstring path = lib_dir + L"\\" + fd.cFileName;
                auto strip = decode_thumb_file(path, THUMB_MAX_W, THUMB_MAX_H, THUMB_MAX_FRAMES, CLR_WELL, CLR_WELL_CHK);
                if (strip) {
                    list->push_back({path, pretty_name_from_path(path), strip.release()});
                }
            } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        HWND tgt = G.launcher_atomic.load();
        if (!G.quitting.load() && G.lib_gen.load() == gen && tgt) {
            auto *msg = new std::pair<uint64_t, std::vector<LibLoadedItem> *>(gen, list);
            if (!PostMessageW(tgt, WM_APP_LIB_DONE, 0, (LPARAM)msg)) {
                for (auto &it : *list) delete it.strip;
                delete list;
                delete msg;
            }
        } else {
            for (auto &it : *list) delete it.strip;
            delete list;
        }
    }).detach();
}

static void request_active_thumb(OverlayItem *ov) {
    if (!ov || ov->thumb || ov->thumb_loading || ov->thumb_failed) return;
    ov->thumb_loading = true;
    std::string id = ov->id;
    std::wstring path = ov->path;
    std::thread([id, path]() {
        auto s = decode_thumb_file(path, THUMB_MAX_W, THUMB_MAX_H, 10, CLR_WELL, CLR_WELL_CHK);
        HWND tgt = G.launcher_atomic.load();
        if (!G.quitting.load() && tgt) {
            auto *p = new std::pair<std::string, ThumbStrip *>(id, s ? s.release() : nullptr);
            if (!PostMessageW(tgt, WM_APP_ACTIVE_THUMB, 0, (LPARAM)p)) {
                delete p->second;
                delete p;
            }
        }
    }).detach();
}

static void ensure_mascot_loaded() {
    if (!G.mascot) {
        G.mascot = decode_thumb_resource(G.hInst, IDR_MASCOT_GIF, MASCOT_SIZE, MASCOT_SIZE, MASCOT_MAX_FRM, CLR_BG);
    }
}

static void release_inactive_tab_previews(LauncherTab keep) {
    if (keep != TAB_LIBRARY) {
        G.lib_gen++;
        G.library_loading = false;
        G.library_loaded = false;
        for (auto &li : G.library) li->preview.reset();
        G.library.clear();
    }
    if (keep != TAB_ONLINE) {
        clear_pending_preview_jobs();
        G.online_gen++;
        G.online_loading = false;
        for (auto &it : G.online) {
            it->preview.reset();
            it->queued = false;
            it->failed = false;
        }
    }
    if (keep != TAB_ACTIVE) {
        G.mascot.reset();
        for (auto &ov : G.overlays) { ov->thumb.reset(); ov->thumb_loading = false; }
    }
}

static void show_toast(const std::wstring &msg) {
    G.toast_text = msg;
    G.toast_until = GetTickCount() + 1850;
    if (G.launcher && IsWindowVisible(G.launcher)) {
        SetTimer(G.launcher, TIMER_TOAST, 1900, nullptr);
        InvalidateRect(G.launcher, nullptr, FALSE);
    }
}

// ---- Hit Action IDs ----
enum HitKind {
    HK_NONE = 0,
    HK_SIDE_ADD,
    HK_TAB_ACTIVE, HK_TAB_LIBRARY, HK_TAB_ONLINE, HK_TAB_SETTINGS, HK_TAB_ABOUT,
    HK_GITHUB,
    HK_UPDATE,
    HK_HOME_UPD,
    HK_QUIT,
    HK_ALL_PAUSE, HK_ALL_HIDE, HK_ALL_CENTER, HK_ALL_CLEAR,
    HK_ACT_SLIDER, HK_ACT_PAUSE, HK_ACT_LOCK, HK_ACT_ONTOP, HK_ACT_REP, HK_ACT_CENTER, HK_ACT_DL, HK_ACT_DEL,
    HK_LIB_ADD, HK_LIB_DL, HK_LIB_DEL, HK_LIB_OPEN_DIR,
    HK_ONL_CAT, HK_ONL_ADD, HK_ONL_SAVE, HK_ONL_DL, HK_ONL_MORE, HK_ONL_REFRESH,
    HK_SET_LANG, HK_SET_THEME, HK_SET_TRAY, HK_SET_MIN, HK_SET_TOP, HK_SET_IDLE, HK_SET_LOCKNEW, HK_SET_SCROLL, HK_SET_RESTORE, HK_SET_AUTO, HK_SET_AUTO_UPD,
    HK_EMPTY_LOCAL, HK_EMPTY_ONLINE
};

// ---- Anti-Aliased Material Design 3 GDI+ Helpers (replaces jagged GDI RoundRect!) ----
static void gdi_round_rect(HDC hdc, int x, int y, int w, int h, int r, HBRUSH fill, HPEN pen) {
    (void)fill; (void)pen;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    REAL rr = std::min((REAL)r, std::min((REAL)w, (REAL)h) * 0.5f);
    GraphicsPath p;
    ctx_round_path(p, (REAL)x + 0.5f, (REAL)y + 0.5f, (REAL)w - 1.0f, (REAL)h - 1.0f, rr);
    if (fill) {
        LOGBRUSH lb{};
        if (GetObject(fill, sizeof(lb), &lb) == sizeof(lb)) {
            SolidBrush br(Color(255, GetRValue(lb.lbColor), GetGValue(lb.lbColor), GetBValue(lb.lbColor)));
            g.FillPath(&br, &p);
        }
    }
    if (pen && pen != G.penNull) {
        LOGPEN lp{};
        if (GetObject(pen, sizeof(lp), &lp) == sizeof(lp)) {
            Pen gp(Color(255, GetRValue(lp.lopnColor), GetGValue(lp.lopnColor), GetBValue(lp.lopnColor)), 1.0f);
            g.DrawPath(&gp, &p);
        }
    }
}

static void gdi_m3_surface(HDC hdc, int x, int y, int w, int h, int r, Color fill, Color border, bool shadow = false) {
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    REAL rr = std::min((REAL)r, std::min((REAL)w, (REAL)h) * 0.5f);
    if (shadow) {
        Color sh = g_is_light ? Color(16, 120, 40, 80) : Color(52, 0, 0, 0);
        GraphicsPath sp;
        ctx_round_path(sp, (REAL)x + 0.5f, (REAL)y + 3.0f, (REAL)w - 1.0f, (REAL)h - 1.0f, rr);
        SolidBrush sb(sh);
        g.FillPath(&sb, &sp);
    }
    GraphicsPath p;
    ctx_round_path(p, (REAL)x + 0.5f, (REAL)y + 0.5f, (REAL)w - 1.0f, (REAL)h - 1.0f, rr);
    if (fill.GetA() > 0) {
        SolidBrush br(fill);
        g.FillPath(&br, &p);
    }
    if (border.GetA() > 0) {
        Pen pen(border, 1.0f);
        g.DrawPath(&pen, &p);
    }
}

static void gdi_blit_strip(HDC hdc, ThumbStrip *s, int x, int y, int w, int h, int clip_top, int clip_bot) {
    gdi_round_rect(hdc, x, y, w, h, 10, G.brWell, G.penWell);
    if (!s) return;
    HBITMAP bm = s->current();
    if (!bm) return;
    int dx = x + (w - s->w) / 2;
    int dy = y + (h - s->h) / 2;
    if (dy + s->h <= clip_top || dy >= clip_bot) return;
    HDC tmp = G.get_scratch_dc(hdc);
    if (!tmp) return;
    HGDIOBJ old = SelectObject(tmp, bm);
    BitBlt(hdc, dx, dy, s->w, s->h, tmp, 0, 0, SRCCOPY);
    SelectObject(tmp, old);
    s->last_rect = {dx, dy, dx + s->w, dy + s->h};
    s->rect_valid = true;
}

// Custom crisp vector icon renderer for sidebar nav, GitHub, and About (matches Linux SVGs!)
static void draw_ui_icon(HDC hdc, int kind, REAL cx, REAL cy, REAL sz, COLORREF col) {
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    Color c(255, GetRValue(col), GetGValue(col), GetBValue(col));
    Pen pen(c, 1.65f);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    pen.SetLineJoin(LineJoinRound);
    SolidBrush br(c);
    REAL s = sz * 0.5f;

    switch (kind) {
        case HK_TAB_ACTIVE: {
            ctx_stroke_round(g, cx - s * 0.90f, cy - s * 0.72f, sz * 0.90f, sz * 0.58f, 2.5f, c, 1.65f);
            g.DrawLine(&pen, cx - s * 0.36f, cy + s * 0.76f, cx + s * 0.36f, cy + s * 0.76f);
            g.DrawLine(&pen, cx, cy + s * 0.44f, cx, cy + s * 0.76f);
            PointF sp[8] = {
                {cx, cy - s * 0.46f}, {cx + s * 0.12f, cy - s * 0.24f},
                {cx + s * 0.32f, cy - s * 0.14f}, {cx + s * 0.12f, cy - s * 0.04f},
                {cx, cy + s * 0.18f}, {cx - s * 0.12f, cy - s * 0.04f},
                {cx - s * 0.32f, cy - s * 0.14f}, {cx - s * 0.12f, cy - s * 0.24f}
            };
            g.FillPolygon(&br, sp, 8);
            break;
        }
        case HK_TAB_LIBRARY: {
            ctx_stroke_round(g, cx - s * 0.84f, cy - s * 0.42f, sz * 0.64f, sz * 0.64f, 2.5f, c, 1.65f);
            g.DrawLine(&pen, cx - s * 0.34f, cy - s * 0.42f, cx - s * 0.34f, cy - s * 0.66f);
            g.DrawLine(&pen, cx - s * 0.34f, cy - s * 0.66f, cx + s * 0.80f, cy - s * 0.66f);
            g.DrawLine(&pen, cx + s * 0.80f, cy - s * 0.66f, cx + s * 0.80f, cy + s * 0.46f);
            g.DrawLine(&pen, cx + s * 0.80f, cy + s * 0.46f, cx + s * 0.44f, cy + s * 0.46f);
            PointF tri[3] = { {cx - s * 0.34f, cy - s * 0.02f}, {cx + s * 0.14f, cy + s * 0.22f}, {cx - s * 0.34f, cy + s * 0.46f} };
            g.FillPolygon(&br, tri, 3);
            break;
        }
        case HK_TAB_ONLINE: {
            g.DrawEllipse(&pen, cx - s * 0.80f, cy - s * 0.80f, sz * 0.80f, sz * 0.80f);
            g.DrawEllipse(&pen, cx - s * 0.36f, cy - s * 0.80f, sz * 0.36f, sz * 0.80f);
            g.DrawLine(&pen, cx - s * 0.80f, cy, cx + s * 0.80f, cy);
            g.FillEllipse(&br, cx + s * 0.46f, cy - s * 0.84f, 4.2f, 4.2f);
            break;
        }
        case HK_TAB_SETTINGS: {
            g.DrawEllipse(&pen, cx - s * 0.32f, cy - s * 0.32f, sz * 0.32f, sz * 0.32f);
            for (int a = 0; a < 8; a++) {
                float rad = (float)a * (3.14159265f / 4.0f);
                g.DrawLine(&pen,
                           cx + cosf(rad) * s * 0.52f, cy + sinf(rad) * s * 0.52f,
                           cx + cosf(rad) * s * 0.84f, cy + sinf(rad) * s * 0.84f);
            }
            g.DrawEllipse(&pen, cx - s * 0.62f, cy - s * 0.62f, sz * 0.62f, sz * 0.62f);
            break;
        }
        case HK_TAB_ABOUT: {
            PointF sp[8] = {
                {cx, cy - s * 0.86f}, {cx + s * 0.24f, cy - s * 0.24f},
                {cx + s * 0.86f, cy}, {cx + s * 0.24f, cy + s * 0.24f},
                {cx, cy + s * 0.86f}, {cx - s * 0.24f, cy + s * 0.24f},
                {cx - s * 0.86f, cy}, {cx - s * 0.24f, cy - s * 0.24f}
            };
            g.DrawPolygon(&pen, sp, 8);
            g.FillEllipse(&br, cx + s * 0.50f, cy + s * 0.50f, 3.6f, 3.6f);
            break;
        }
        case HK_GITHUB: {
            // Crisp GitHub silhouette emblem
            g.FillEllipse(&br, cx - s * 0.84f, cy - s * 0.84f, sz * 0.84f, sz * 0.84f);
            SolidBrush cut(Color(255, 22, 26, 39));
            g.FillEllipse(&cut, cx - s * 0.48f, cy - s * 0.34f, sz * 0.48f, sz * 0.36f);
            PointF lEar[3] = { {cx - s * 0.40f, cy - s * 0.24f}, {cx - s * 0.38f, cy - s * 0.56f}, {cx - s * 0.14f, cy - s * 0.34f} };
            PointF rEar[3] = { {cx + s * 0.40f, cy - s * 0.24f}, {cx + s * 0.38f, cy - s * 0.56f}, {cx + s * 0.14f, cy - s * 0.34f} };
            g.FillPolygon(&cut, lEar, 3);
            g.FillPolygon(&cut, rEar, 3);
            g.FillRectangle(&cut, cx - s * 0.22f, cy + s * 0.28f, sz * 0.22f, sz * 0.30f);
            break;
        }
        case HK_UPDATE: {
            g.DrawArc(&pen, cx - s * 0.72f, cy - s * 0.72f, sz * 0.72f, sz * 0.72f, 200.0f, 140.0f);
            g.DrawArc(&pen, cx - s * 0.72f, cy - s * 0.72f, sz * 0.72f, sz * 0.72f, 20.0f, 140.0f);
            PointF a1[3] = { {cx + s * 0.56f, cy - s * 0.62f}, {cx + s * 0.72f, cy - s * 0.14f}, {cx + s * 0.28f, cy - s * 0.26f} };
            PointF a2[3] = { {cx - s * 0.56f, cy + s * 0.62f}, {cx - s * 0.72f, cy + s * 0.14f}, {cx - s * 0.28f, cy + s * 0.26f} };
            g.DrawLines(&pen, a1, 3);
            g.DrawLines(&pen, a2, 3);
            break;
        }
        case HK_ACT_ONTOP: {
            if (G.settings.always_on_top) {
                PointF diamond[4] = {
                    {cx, cy - s * 0.72f}, {cx + s * 0.78f, cy - s * 0.24f},
                    {cx, cy + s * 0.24f}, {cx - s * 0.78f, cy - s * 0.24f}
                };
                g.DrawPolygon(&pen, diamond, 4);
                g.DrawLine(&pen, cx - s * 0.76f, cy + s * 0.22f, cx, cy + s * 0.66f);
                g.DrawLine(&pen, cx, cy + s * 0.66f, cx + s * 0.76f, cy + s * 0.22f);
            } else {
                g.DrawRectangle(&pen, cx - s * 0.72f, cy - s * 0.62f, sz * 0.72f, sz * 0.50f);
                g.DrawLine(&pen, cx, cy + s * 0.38f, cx, cy + s * 0.66f);
                g.DrawLine(&pen, cx - s * 0.38f, cy + s * 0.68f, cx + s * 0.38f, cy + s * 0.68f);
            }
            break;
        }
        case HK_ACT_DL:
        case HK_LIB_DL:
        case HK_ONL_DL: {
            g.DrawLine(&pen, cx, cy - s * 0.74f, cx, cy + s * 0.34f);
            PointF arr[3] = { {cx - s * 0.48f, cy - s * 0.08f}, {cx, cy + s * 0.42f}, {cx + s * 0.48f, cy - s * 0.08f} };
            g.DrawLines(&pen, arr, 3);
            g.DrawLine(&pen, cx - s * 0.68f, cy + s * 0.76f, cx + s * 0.68f, cy + s * 0.76f);
            break;
        }
        case HK_QUIT: {
            g.DrawLine(&pen, cx, cy - s * 0.82f, cx, cy - s * 0.08f);
            g.DrawArc(&pen, cx - s * 0.72f, cy - s * 0.64f, sz * 0.72f, sz * 0.72f, -45.0f, 270.0f);
            break;
        }
        default: break;
    }
}

static void draw_badge(HDC hdc, int x, int y, const std::wstring &txt, HBRUSH bg, COLORREF fg, int &out_w) {
    SelectObject(hdc, G.fSm);
    SIZE sz{}; GetTextExtentPoint32W(hdc, txt.c_str(), (int)txt.size(), &sz);
    int w = sz.cx + 16, h = 20;
    gdi_round_rect(hdc, x, y, w, h, 10, bg, G.penNull);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, fg);
    RECT r{x, y, x + w, y + h};
    DrawTextW(hdc, txt.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    out_w = w;
}

static void draw_btn(HDC hdc, RECT rc, const std::wstring &txt, bool primary, int hit_kind, int idx = 0, const std::string &s = "") {
    int hi = (int)G.hits.size();
    bool hov = (G.hover_hit == hi);
    int bw = rc.right - rc.left, bh = rc.bottom - rc.top;
    int rad = bh / 2; // Material 3 full pill!
    if (primary) {
        Graphics g(hdc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        // Subtle pink glow elevation shadow
        GraphicsPath sp;
        ctx_round_path(sp, (REAL)rc.left + 1.0f, (REAL)rc.top + 3.0f, (REAL)bw - 2.0f, (REAL)bh - 1.0f, (REAL)rad);
        SolidBrush glow(g_is_light ? Color(hov ? 68 : 48, 184, 41, 111) : Color(hov ? 78 : 54, 232, 93, 159));
        g.FillPath(&glow, &sp);
        GraphicsPath bp;
        ctx_round_path(bp, (REAL)rc.left + 0.5f, (REAL)rc.top + 0.5f, (REAL)bw - 1.0f, (REAL)bh - 1.0f, (REAL)rad);
        Color c1 = g_is_light ? (hov ? Color(255, 209, 54, 130) : Color(255, 194, 46, 119))
                              : (hov ? Color(255, 244, 108, 172) : Color(255, 232, 93, 159));
        Color c2 = g_is_light ? (hov ? Color(255, 240, 104, 166) : Color(255, 229, 89, 154))
                              : (hov ? Color(255, 255, 156, 204) : Color(255, 255, 130, 189));
        LinearGradientBrush lgb(PointF((REAL)rc.left, (REAL)rc.top), PointF((REAL)rc.right, (REAL)rc.bottom), c1, c2);
        g.FillPath(&lgb, &bp);
    } else {
        Color bgc = g_is_light
            ? (hov ? Color(245, 255, 240, 246) : Color(192, 255, 255, 255))
            : (hov ? Color(224, 38, 42, 60)    : Color(178, 28, 32, 46));
        Color bdc = g_is_light
            ? (hov ? Color(68, 184, 41, 111) : Color(30, 90, 30, 60))
            : (hov ? Color(60, 255, 255, 255) : Color(24, 255, 255, 255));
        gdi_m3_surface(hdc, rc.left, rc.top, bw, bh, rad, bgc, bdc, false);
    }
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, primary ? CLR_TEXT_DARK : CLR_TEXT);
    SelectObject(hdc, primary ? G.fBold : G.fSm);
    if (!txt.empty()) {
        DrawTextW(hdc, txt.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    G.hits.push_back({rc, hit_kind, idx, s});
}

static void draw_toggle_row(HDC hdc, int x, int y, int w,
                            const std::wstring &title, const std::wstring &sub,
                            bool on, int hit_kind, int anim_slot = -1, bool enabled = true) {
    int h = 64;
    RECT rc{x, y, x + w, y + h};
    int hi = (int)G.hits.size();
    bool hov = enabled && (G.hover_hit == hi);
    Color bgc = g_is_light
        ? (hov ? Color(246, 255, 255, 255) : Color(214, 255, 255, 255))
        : (hov ? Color(220, 28, 32, 47)    : Color(188, 20, 23, 34));
    Color bdc = g_is_light
        ? (hov ? Color(80, 184, 41, 111) : Color(26, 90, 30, 60))
        : (hov ? Color(90, 255, 140, 194) : Color(22, 255, 255, 255));
    gdi_m3_surface(hdc, x, y, w, h, 18, bgc, bdc, true);

    SetBkMode(hdc, TRANSPARENT);
    SelectObject(hdc, G.fBold);
    SetTextColor(hdc, enabled ? CLR_TEXT : CLR_MUTED);
    RECT tr{x + 18, y + 12, x + w - 82, y + 32};
    DrawTextW(hdc, title.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE);
    SelectObject(hdc, G.fSm);
    SetTextColor(hdc, CLR_MUTED);
    RECT sr{x + 18, y + 34, x + w - 82, y + 53};
    DrawTextW(hdc, sub.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

    float t = on ? 1.0f : 0.0f;
    if (anim_slot >= 0 && anim_slot < 8 && G.toggle_anim_init) {
        t = std::clamp(G.toggle_anim[anim_slot], 0.0f, 1.0f);
    }
    int sx = x + w - 64, sy = y + 18, sw = 48, sh = 28;
    // M3 thick pill switch with smooth animated thumb + color morph
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
    Color offTrk = g_is_light ? Color(255, 230, 214, 224) : Color(255, 48, 52, 70);
    Color onTrk  = g_is_light ? Color(255, 194, 46, 119)  : Color(255, 232, 93, 159);
    auto lerp_u8 = [&](BYTE a, BYTE b) { return (BYTE)(a + (b - a) * t); };
    Color trkCol(enabled ? 255 : 115,
                 lerp_u8(offTrk.GetR(), onTrk.GetR()),
                 lerp_u8(offTrk.GetG(), onTrk.GetG()),
                 lerp_u8(offTrk.GetB(), onTrk.GetB()));
    ctx_fill_round(g, (REAL)sx, (REAL)sy, (REAL)sw, (REAL)sh, 14.0f, trkCol);
    if (t < 0.99f) {
        Color ob = g_is_light ? Color((BYTE)((1.0f - t) * 140), 130, 100, 115) : Color((BYTE)((1.0f - t) * 120), 180, 180, 200);
        ctx_stroke_round(g, (REAL)sx + 0.75f, (REAL)sy + 0.75f, (REAL)sw - 1.5f, (REAL)sh - 1.5f, 13.5f, ob, 1.5f);
    }
    REAL kr = 8.0f + 3.0f * t; // M3 thumb grows slightly when checked!
    REAL kcx = (REAL)sx + 14.0f + 20.0f * t;
    REAL kcy = (REAL)sy + 14.0f;
    SolidBrush kb(enabled ? Color(255, 255, 255, 255) : Color(165, 220, 220, 225));
    g.FillEllipse(&kb, kcx - kr, kcy - kr, kr * 2.0f, kr * 2.0f);

    if (enabled) G.hits.push_back({rc, hit_kind, 0, ""});
}

// Pre-render 3 soft radial pink gradient bitmaps (zero std::exp() per frame -> silky ~30 FPS!)
static std::unique_ptr<Bitmap> make_win_radial_blob(BYTE r, BYTE g, BYTE b, float peak_alpha) {
    const int S = App::ORB_BLOB_SIZE;
    auto bmp = std::make_unique<Bitmap>(S, S, PixelFormat32bppPARGB);
    Graphics gr(bmp.get());
    gr.Clear(Color(0, 0, 0, 0));
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    GraphicsPath path;
    path.AddEllipse(0.0f, 0.0f, (REAL)S, (REAL)S);
    PathGradientBrush pgb(&path);
    pgb.SetCenterPoint(PointF(S * 0.5f, S * 0.5f));
    pgb.SetCenterColor(Color((BYTE)(peak_alpha * 255.0f), r, g, b));
    Color colors[5] = {
        Color(0, r, g, b),
        Color((BYTE)(peak_alpha * 0.12f * 255.0f), r, g, b),
        Color((BYTE)(peak_alpha * 0.36f * 255.0f), r, g, b),
        Color((BYTE)(peak_alpha * 0.72f * 255.0f), r, g, b),
        Color((BYTE)(peak_alpha * 255.0f), r, g, b)
    };
    REAL pos[5] = { 0.0f, 0.24f, 0.50f, 0.76f, 1.0f };
    pgb.SetInterpolationColors(colors, pos, 5);
    gr.FillPath(&pgb, &path);
    return bmp;
}

static void ensure_win_orb_blobs() {
    if (G.orb_blobs_ready && G.orb_blobs_light == g_is_light) return;
    if (g_is_light) {
        G.orb_blobs[0] = make_win_radial_blob(255, 108, 178, 0.24f);
        G.orb_blobs[1] = make_win_radial_blob(235, 138, 245, 0.18f);
        G.orb_blobs[2] = make_win_radial_blob(255, 168, 204, 0.16f);
    } else {
        G.orb_blobs[0] = make_win_radial_blob(255, 72, 158, 0.38f);
        G.orb_blobs[1] = make_win_radial_blob(230, 92, 204, 0.28f);
        G.orb_blobs[2] = make_win_radial_blob(255, 122, 184, 0.18f);
    }
    G.orb_blobs_light = g_is_light;
    G.orb_blobs_ready = true;
}

// Render silky-smooth animated radial pink backdrop (M3 Dark Obsidian & M3 Light Sakura Blossom)
static void draw_ambient_pink_orb_bg(HDC hdc, int W, int H, int sidebar_w) {
    ensure_win_orb_blobs();
    Graphics g(hdc);
    g.SetCompositingMode(CompositingModeSourceCopy);
    SolidBrush baseBr(g_is_light ? Color(255, 255, 247, 251) : Color(255, 8, 9, 15));
    g.FillRectangle(&baseBr, 0, 0, W, H);

    g.SetCompositingMode(CompositingModeSourceOver);
    g.SetInterpolationMode(InterpolationModeBilinear);
    const double t = G.orb_t;
    const double m = std::max((double)W, (double)H);

    auto draw_blob = [&](int idx, double cx, double cy, double rx, double ry) {
        if (!G.orb_blobs[idx]) return;
        g.DrawImage(G.orb_blobs[idx].get(),
                    (REAL)(cx - rx), (REAL)(cy - ry),
                    (REAL)(rx * 2.0), (REAL)(ry * 2.0));
    };

    double r1 = m * (0.44 + 0.055 * std::sin(t * 0.57));
    double r2 = m * (0.38 + 0.048 * std::cos(t * 0.49));
    double r3 = m * (0.31 + 0.035 * std::sin(t * 0.44 + 0.5));

    draw_blob(0, W * (0.62 + 0.26 * std::sin(t * 0.42)),       H * (0.44 + 0.28 * std::cos(t * 0.31)),       r1 * 1.12, r1 * 0.92);
    draw_blob(1, W * (0.28 + 0.24 * std::cos(t * 0.27 + 1.2)), H * (0.72 + 0.22 * std::sin(t * 0.37 + 0.8)), r2 * 1.06, r2 * 0.94);
    draw_blob(2, W * (0.48 + 0.32 * std::sin(t * 0.22 + 2.4)), H * (0.16 + 0.16 * std::cos(t * 0.30 + 1.6)), r3 * 1.18, r3 * 0.88);

    // Subtle frosted sidebar scrim for clear M3 hierarchy
    SolidBrush sbBr(g_is_light ? Color(180, 255, 242, 248) : Color(158, 13, 15, 22));
    g.FillRectangle(&sbBr, 0, 0, sidebar_w, H);
}

static void paint_launcher(HWND hwnd, HDC hdcOut, const RECT &paintRc) {
    RECT rc; GetClientRect(hwnd, &rc);
    int W = rc.right, H = rc.bottom;
    if (W <= 0 || H <= 0) return;

    if (!G.ensure_backbuffer(hdcOut, W, H)) return;
    HDC hdc = G.back_dc;

    if (G.mascot) G.mascot->rect_valid = false;
    for (auto &ov : G.overlays) if (ov->thumb) ov->thumb->rect_valid = false;
    for (auto &li : G.library)  if (li->preview) li->preview->rect_valid = false;
    for (auto &it : G.online)   if (it->preview) it->preview->rect_valid = false;

    const int SB_W = 236;
    draw_ambient_pink_orb_bg(hdc, W, H, SB_W);
    G.hits.clear();

    // Subtle frosted sidebar divider
    HGDIOBJ op = SelectObject(hdc, G.penDivider);
    MoveToEx(hdc, SB_W, 0, nullptr); LineTo(hdc, SB_W, H);
    SelectObject(hdc, op);

    // Crisp high-res bicubic-downscaled pink chibi logo in sidebar header (52x52!)
    draw_sharp_logo(hdc, 15, 14, 52);
    SetBkMode(hdc, TRANSPARENT);
    SelectObject(hdc, G.fTitle);
    SetTextColor(hdc, CLR_TEXT);
    RECT br{76, 16, SB_W - 12, 42};
    DrawTextW(hdc, L"gifanima", -1, &br, DT_LEFT | DT_SINGLELINE);
    SelectObject(hdc, G.fSm);
    SetTextColor(hdc, CLR_PINK);
    RECT bsr{76, 42, SB_W - 12, 58};
    DrawTextW(hdc, (TW(STR_BRAND_SUB_DESKTOP) + L" • v2.10.3").c_str(), -1, &bsr, DT_LEFT | DT_SINGLELINE);

    draw_btn(hdc, {14, 82, SB_W - 14, 118}, L"+  " + TW(STR_BTN_ADD_GIF), true, HK_SIDE_ADD);

    std::wstring nav_lbl[] = { TW(STR_NAV_ACTIVE), TW(STR_NAV_LIBRARY), TW(STR_NAV_ONLINE), TW(STR_NAV_SETTINGS), TW(STR_NAV_ABOUT) };
    int nav_hk[] = { HK_TAB_ACTIVE, HK_TAB_LIBRARY, HK_TAB_ONLINE, HK_TAB_SETTINGS, HK_TAB_ABOUT };
    for (int i = 0; i < 5; i++) {
        int ny = 136 + i * 44;
        RECT nrc{12, ny, SB_W - 12, ny + 38};
        bool sel = (G.tab == (LauncherTab)i);
        bool hov = (G.hover_hit == (int)G.hits.size());
        if (sel || hov) {
            Color bgc = sel
                ? (g_is_light ? Color(36, 184, 41, 111) : Color(44, 255, 118, 184))
                : (g_is_light ? Color(18, 184, 41, 111) : Color(16, 255, 255, 255));
            Color bdc = sel
                ? (g_is_light ? Color(56, 184, 41, 111) : Color(62, 255, 140, 194))
                : Color(0, 0, 0, 0);
            gdi_m3_surface(hdc, nrc.left, nrc.top, nrc.right - nrc.left, 38, 19, bgc, bdc, false);
        }
        COLORREF fg = sel ? CLR_PINK : (hov ? CLR_TEXT : CLR_MUTED);
        draw_ui_icon(hdc, nav_hk[i], (REAL)(nrc.left + 22), (REAL)(ny + 19), 18.0f, fg);
        SetTextColor(hdc, sel ? CLR_PINK : CLR_TEXT);
        SelectObject(hdc, sel ? G.fBold : G.fBody);
        RECT tr{50, ny, SB_W - 56, ny + 38};
        DrawTextW(hdc, nav_lbl[i].c_str(), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (i == 0) {
            int bw = 0;
            draw_badge(hdc, SB_W - 46, ny + 9, std::to_wstring(G.overlays.size()),
                       G.overlays.empty() ? G.brBtnDark : G.brPinkDim,
                       G.overlays.empty() ? CLR_MUTED : CLR_PINK, bw);
        } else if (i == 1 && G.library_loaded) {
            int bw = 0;
            draw_badge(hdc, SB_W - 46, ny + 9, std::to_wstring(G.library.size()), G.brBtnDark, CLR_TEXT, bw);
        }
        G.hits.push_back({nrc, nav_hk[i], i, ""});
    }

    // Footer: GitHub pill + Quit (generous bottom margin)
    {
        RECT ghrc{14, H - 92, SB_W - 14, H - 58};
        bool ghhov = (G.hover_hit == (int)G.hits.size());
        Color bgc = g_is_light ? (ghhov ? Color(246, 255, 240, 246) : Color(196, 255, 255, 255))
                               : (ghhov ? Color(40, 255, 118, 184)  : Color(18, 255, 255, 255));
        Color bdc = ghhov ? (g_is_light ? Color(90, 184, 41, 111) : Color(96, 255, 140, 194))
                          : (g_is_light ? Color(32, 90, 30, 60)   : Color(24, 255, 255, 255));
        gdi_m3_surface(hdc, ghrc.left, ghrc.top, ghrc.right - ghrc.left, 34, 17, bgc, bdc, false);
        draw_ui_icon(hdc, HK_GITHUB, (REAL)(ghrc.left + 24), (REAL)(ghrc.top + 17), 16.0f, ghhov ? CLR_PINK : CLR_TEXT);
        SelectObject(hdc, G.fBold);
        SetTextColor(hdc, ghhov ? CLR_PINK : CLR_TEXT);
        RECT ght{ghrc.left + 44, ghrc.top, ghrc.right - 12, ghrc.bottom};
        DrawTextW(hdc, TW(STR_BTN_GITHUB).c_str(), -1, &ght, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        G.hits.push_back({ghrc, HK_GITHUB, 0, ""});
    }
    {
        RECT qrc{14, H - 52, SB_W - 14, H - 20};
        bool qhov = (G.hover_hit == (int)G.hits.size());
        if (qhov) {
            gdi_m3_surface(hdc, qrc.left, qrc.top, qrc.right - qrc.left, 32, 16,
                           g_is_light ? Color(18, 90, 30, 60) : Color(18, 255, 255, 255), Color(0, 0, 0, 0), false);
        }
        draw_ui_icon(hdc, HK_QUIT, (REAL)(qrc.left + 24), (REAL)(qrc.top + 16), 15.0f, qhov ? CLR_TEXT : CLR_MUTED);
        SelectObject(hdc, G.fSm);
        SetTextColor(hdc, qhov ? CLR_TEXT : CLR_MUTED);
        RECT qt{qrc.left + 44, qrc.top, qrc.right - 12, qrc.bottom};
        DrawTextW(hdc, TW(STR_BTN_QUIT).c_str(), -1, &qt, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        G.hits.push_back({qrc, HK_QUIT, 0, ""});
    }

    // Discreet icon-only Updates button tucked into the top-right corner of the app
    {
        RECT urc{W - 42, 10, W - 14, 38};
        bool uhov = (G.hover_hit == (int)G.hits.size());
        if (uhov || G.update_available) {
            Color bgc = G.update_available
                ? (g_is_light ? Color(36, 184, 41, 111) : Color(42, 255, 118, 184))
                : (g_is_light ? Color(22, 90, 30, 60)   : Color(24, 255, 255, 255));
            gdi_m3_surface(hdc, urc.left, urc.top, 28, 28, 14, bgc, Color(0, 0, 0, 0), false);
        }
        COLORREF ufg = G.update_available ? CLR_PINK : (uhov ? CLR_TEXT : CLR_MUTED);
        draw_ui_icon(hdc, HK_UPDATE, (REAL)(urc.left + 14), (REAL)(urc.top + 14), 15.0f, ufg);
        G.hits.push_back({urc, HK_HOME_UPD, 0, ""});
    }

    int CX = SB_W + 28;
    int CW = std::max(100, W - SB_W - 56);
    int Y0 = 28 + (int)std::lround((1.0 - (1.0 - std::pow(1.0 - std::clamp(G.tab_anim_t, 0.0, 1.0), 3.0))) * 10.0);

    if (G.tab == TAB_ACTIVE) {
        SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
        RECT hr{CX, Y0, CX + CW - 140, Y0 + 30};
        DrawTextW(hdc, TW(STR_ACTIVE_TITLE).c_str(), -1, &hr, DT_LEFT | DT_SINGLELINE);
        SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
        RECT sr{CX, Y0 + 31, CX + CW - 140, Y0 + 49};
        std::wstring mode_lbl = TW(G.settings.always_on_top ? STR_ACTIVE_SUB_TOP : STR_ACTIVE_SUB_DESK);
        DrawTextW(hdc, (mode_lbl + L" • " + TW(STR_ACTIVE_SUB)).c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_btn(hdc, {CX + CW - 122, Y0 + 6, CX + CW, Y0 + 40}, L"+ " + TW(STR_BTN_ADD), true, HK_SIDE_ADD);

        int ty = Y0 + 58;
        draw_btn(hdc, {CX, ty, CX + 114, ty + 30}, TW(G.all_paused ? STR_RESUME_ALL : STR_PAUSE_ALL), false, HK_ALL_PAUSE);
        draw_btn(hdc, {CX + 122, ty, CX + 234, ty + 30}, TW(G.all_hidden ? STR_SHOW_ALL : STR_HIDE_ALL), false, HK_ALL_HIDE);
        draw_btn(hdc, {CX + 242, ty, CX + 340, ty + 30}, TW(STR_CENTER_ALL), false, HK_ALL_CENTER);
        draw_btn(hdc, {CX + CW - 86, ty, CX + CW, ty + 30}, TW(STR_CLEAR_ALL), false, HK_ALL_CLEAR);

        int top = ty + 48;
        G.content_top = top;
        if (G.overlays.empty()) {
            ensure_mascot_loaded();
            int mh = G.mascot ? G.mascot->h : MASCOT_SIZE;
            int mw = G.mascot ? G.mascot->w : MASCOT_SIZE;
            int cy = top + std::max(20, (H - top - 290) / 2);
            int mx = CX + (CW - mw) / 2;
            if (G.mascot && G.mascot->current()) {
                HDC tmp = G.get_scratch_dc(hdc);
                if (tmp) {
                    HGDIOBJ old = SelectObject(tmp, G.mascot->current());
                    BLENDFUNCTION bf{};
                    bf.BlendOp = AC_SRC_OVER;
                    bf.SourceConstantAlpha = 255;
                    bf.AlphaFormat = AC_SRC_ALPHA;
                    AlphaBlend(hdc, mx, cy, mw, mh, tmp, 0, 0, mw, mh, bf);
                    SelectObject(tmp, old);
                    G.mascot->last_rect = {mx, cy, mx + mw, cy + mh};
                    G.mascot->rect_valid = true;
                }
            }
            int text_y = cy + mh + 12;
            SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
            RECT et{CX, text_y, CX + CW, text_y + 28};
            DrawTextW(hdc, TW(STR_EMPTY_TITLE).c_str(), -1, &et, DT_CENTER | DT_SINGLELINE);
            SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
            RECT ed{CX, text_y + 30, CX + CW, text_y + 52};
            DrawTextW(hdc, TW(STR_EMPTY_DESC).c_str(), -1, &ed, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_btn(hdc, {CX + CW / 2 - 178, text_y + 66, CX + CW / 2 - 8, text_y + 104}, TW(STR_EMPTY_LOCAL), true, HK_EMPTY_LOCAL);
            draw_btn(hdc, {CX + CW / 2 + 8, text_y + 66, CX + CW / 2 + 178, text_y + 104}, TW(STR_EMPTY_ONLINE), false, HK_EMPTY_ONLINE);
            G.content_h = H;
        } else {
            int cols = std::max(1, CW / 244);
            int card_w = (CW - (cols - 1) * 14) / cols;
            int card_h = 266;
            for (size_t i = 0; i < G.overlays.size(); i++) {
                auto &ov = G.overlays[i];
                int col = (int)i % cols, row = (int)i / cols;
                int x = CX + col * (card_w + 14);
                int y = top + row * (card_h + 14) - G.scroll_y;
                if (y + card_h < top || y > H) continue;
                if (!ov->thumb && !ov->thumb_loading && !ov->thumb_failed) request_active_thumb(ov.get());

                gdi_m3_surface(hdc, x, y, card_w, card_h, 20,
                               g_is_light ? Color(216, 255, 255, 255) : Color(194, 20, 23, 34),
                               g_is_light ? Color(26, 90, 30, 60)     : Color(22, 255, 255, 255), true);
                gdi_blit_strip(hdc, ov->thumb.get(), x + 10, y + 10, card_w - 20, 124, top, H);

                SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_TEXT);
                RECT tr{x + 12, y + 142, x + card_w - 12, y + 162};
                DrawTextW(hdc, ov->name.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

                int bx = x + 12, bw = 0;
                draw_badge(hdc, bx, y + 166, std::to_wstring((int)std::lround(ov->scale * 100)) + L"%", G.brAccentDim, CLR_PINK, bw);
                bx += bw + 5;
                if (ov->paused || G.all_paused) { draw_badge(hdc, bx, y + 166, TW(STR_BADGE_PAUSED), G.brWarnDim, CLR_WARN, bw); bx += bw + 5; }
                else if (G.idle_paused) { draw_badge(hdc, bx, y + 166, TW(STR_BADGE_IDLE), G.brBtnDark, CLR_MUTED, bw); bx += bw + 5; }
                if (ov->locked) { draw_badge(hdc, bx, y + 166, TW(STR_BADGE_LOCKED), G.brWarnDim, CLR_WARN, bw); }

                int slx = x + 12, slw = card_w - 24, sly = y + 202;
                RECT slrc{slx, sly - 10, slx + slw, sly + 10};
                double norm = std::clamp((ov->scale - 0.15) / (3.5 - 0.15), 0.0, 1.0);
                {
                    Graphics sg(hdc);
                    sg.SetSmoothingMode(SmoothingModeAntiAlias);
                    ctx_fill_round(sg, (REAL)slx, (REAL)sly - 2.0f, (REAL)slw, 4.0f, 2.0f,
                                   g_is_light ? Color(36, 61, 31, 46) : Color(36, 255, 255, 255));
                    REAL fw = (REAL)(slw * norm);
                    if (fw > 1.5f) {
                        GraphicsPath fp; ctx_round_path(fp, (REAL)slx, (REAL)sly - 2.0f, fw, 4.0f, 2.0f);
                        LinearGradientBrush lgb(PointF((REAL)slx, (REAL)sly), PointF((REAL)slx + fw, (REAL)sly),
                                                g_is_light ? Color(255, 184, 41, 111) : Color(255, 232, 93, 159),
                                                g_is_light ? Color(255, 232, 93, 159) : Color(255, 255, 140, 194));
                        sg.FillPath(&lgb, &fp);
                    }
                    REAL kx = (REAL)slx + fw;
                    SolidBrush kb(Color(255, 255, 255, 255));
                    Pen kp(g_is_light ? Color(255, 184, 41, 111) : Color(255, 255, 140, 194), 1.8f);
                    sg.FillEllipse(&kb, kx - 6.0f, (REAL)sly - 6.0f, 12.0f, 12.0f);
                    sg.DrawEllipse(&kp, kx - 6.0f, (REAL)sly - 6.0f, 12.0f, 12.0f);
                }
                G.hits.push_back({slrc, HK_ACT_SLIDER, (int)i, ""});

                // Essential toolbar: Pause, (Lock ONLY in Overlay mode), Top/Desktop, Download, Remove
                int n_btns = G.settings.always_on_top ? 5 : 4;
                int abw = (card_w - 24 - (n_btns - 1) * 4) / n_btns;
                int aby = y + 224;
                int bi = 0;
                draw_btn(hdc, {x + 12 + bi * (abw + 4), aby, x + 12 + bi * (abw + 4) + abw, aby + 28}, TW(ov->paused ? STR_ACT_PLAY : STR_ACT_PAUSE), false, HK_ACT_PAUSE, (int)i);
                bi++;
                if (G.settings.always_on_top) {
                    draw_btn(hdc, {x + 12 + bi * (abw + 4), aby, x + 12 + bi * (abw + 4) + abw, aby + 28}, TW(ov->locked ? STR_ACT_UNLOCK : STR_ACT_LOCK), false, HK_ACT_LOCK, (int)i);
                    bi++;
                }
                {
                    RECT trc{x + 12 + bi * (abw + 4), aby, x + 12 + bi * (abw + 4) + abw, aby + 28};
                    draw_btn(hdc, trc, L"", false, HK_ACT_ONTOP, (int)i);
                    COLORREF tc = G.settings.always_on_top ? CLR_PINK : CLR_TEXT;
                    draw_ui_icon(hdc, HK_ACT_ONTOP, (REAL)(trc.left + trc.right) * 0.5f, (REAL)(trc.top + trc.bottom) * 0.5f, 13.0f, tc);
                    bi++;
                }
                {
                    RECT dlrc{x + 12 + bi * (abw + 4), aby, x + 12 + bi * (abw + 4) + abw, aby + 28};
                    draw_btn(hdc, dlrc, L"", false, HK_ACT_DL, (int)i);
                    draw_ui_icon(hdc, HK_ACT_DL, (REAL)(dlrc.left + dlrc.right) * 0.5f, (REAL)(dlrc.top + dlrc.bottom) * 0.5f, 13.0f, CLR_TEXT);
                    bi++;
                }
                draw_btn(hdc, {x + 12 + bi * (abw + 4), aby, x + 12 + bi * (abw + 4) + abw, aby + 28}, L"X", false, HK_ACT_DEL, (int)i);
            }
            int rows = ((int)G.overlays.size() + cols - 1) / cols;
            G.content_h = top + rows * (card_h + 14) + 20;
        }
    } else if (G.tab == TAB_LIBRARY) {
        SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
        RECT hr{CX, Y0, CX + CW - 200, Y0 + 30};
        DrawTextW(hdc, TW(STR_LIB_TITLE).c_str(), -1, &hr, DT_LEFT | DT_SINGLELINE);
        SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
        RECT sr{CX, Y0 + 31, CX + CW - 200, Y0 + 49};
        DrawTextW(hdc, TW(STR_LIB_SUB).c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_btn(hdc, {CX + CW - 220, Y0 + 6, CX + CW - 118, Y0 + 40}, TW(STR_LIB_OPEN_DIR), false, HK_LIB_OPEN_DIR);
        draw_btn(hdc, {CX + CW - 110, Y0 + 6, CX + CW, Y0 + 40}, L"+ " + TW(STR_BTN_ADD), true, HK_SIDE_ADD);

        int top = Y0 + 66;
        G.content_top = top;
        if (G.library_loading) {
            SelectObject(hdc, G.fBody); SetTextColor(hdc, CLR_MUTED);
            RECT er{CX, top + 80, CX + CW, top + 120};
            DrawTextW(hdc, TW(STR_LIB_LOADING).c_str(), -1, &er, DT_CENTER | DT_SINGLELINE);
            G.content_h = H;
        } else if (G.library.empty()) {
            SelectObject(hdc, G.fBody); SetTextColor(hdc, CLR_MUTED);
            RECT er{CX, top + 80, CX + CW, top + 120};
            DrawTextW(hdc, TW(STR_LIB_EMPTY_DESC).c_str(), -1, &er, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            G.content_h = H;
        } else {
            int cols = std::max(1, CW / 224);
            int card_w = (CW - (cols - 1) * 14) / cols;
            int card_h = 224;
            for (size_t i = 0; i < G.library.size(); i++) {
                auto &li = G.library[i];
                int col = (int)i % cols, row = (int)i / cols;
                int x = CX + col * (card_w + 14);
                int y = top + row * (card_h + 14) - G.scroll_y;
                if (y + card_h < top || y > H) continue;
                gdi_m3_surface(hdc, x, y, card_w, card_h, 20,
                               g_is_light ? Color(216, 255, 255, 255) : Color(194, 20, 23, 34),
                               g_is_light ? Color(26, 90, 30, 60)     : Color(22, 255, 255, 255), true);
                gdi_blit_strip(hdc, li->preview.get(), x + 10, y + 10, card_w - 20, 124, top, H);
                SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_TEXT);
                RECT tr{x + 12, y + 142, x + card_w - 12, y + 162};
                DrawTextW(hdc, li->name.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                draw_btn(hdc, {x + 12, y + 176, x + card_w - 86, y + 208}, TW(STR_BTN_ADD), true, HK_LIB_ADD, (int)i);
                {
                    RECT dlrc{x + card_w - 80, y + 176, x + card_w - 48, y + 208};
                    draw_btn(hdc, dlrc, L"", false, HK_LIB_DL, (int)i);
                    draw_ui_icon(hdc, HK_LIB_DL, (REAL)(dlrc.left + dlrc.right) * 0.5f, (REAL)(dlrc.top + dlrc.bottom) * 0.5f, 13.0f, CLR_TEXT);
                }
                draw_btn(hdc, {x + card_w - 44, y + 176, x + card_w - 12, y + 208}, L"X", false, HK_LIB_DEL, (int)i);
            }
            int rows = ((int)G.library.size() + cols - 1) / cols;
            G.content_h = top + rows * (card_h + 14) + 20;
        }
    } else if (G.tab == TAB_ONLINE) {
        SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
        RECT hr{CX, Y0, CX + CW, Y0 + 30};
        DrawTextW(hdc, TW(STR_ONL_TITLE).c_str(), -1, &hr, DT_LEFT | DT_SINGLELINE);
        SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
        RECT sr{CX, Y0 + 31, CX + CW, Y0 + 49};
        DrawTextW(hdc, TW(STR_ONL_SUB).c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

        int py = Y0 + 56;
        // Unified compact M3 toolbar: Search + Source ComboBox + Refresh button
        gdi_m3_surface(hdc, CX, py, CW, 42, 18,
                       g_is_light ? Color(210, 255, 255, 255) : Color(172, 20, 23, 34),
                       g_is_light ? Color(32, 90, 30, 60)     : Color(24, 255, 255, 255), false);
        draw_btn(hdc, {CX + CW - 40, py + 6, CX + CW - 6, py + 36}, L"↻", false, HK_ONL_REFRESH);
        py += 50;

        auto cats = categories_for_src(G.online_src);
        int px = CX;
        for (const auto &cat : cats) {
            std::wstring wc = utf8_to_wide(cat);
            SelectObject(hdc, G.fSm);
            SIZE sz{}; GetTextExtentPoint32W(hdc, wc.c_str(), (int)wc.size(), &sz);
            int pw = sz.cx + 22;
            if (px + pw > CX + CW) { px = CX; py += 29; }
            RECT prc{px, py, px + pw, py + 23};
            bool act = (cat == G.online_cat);
            gdi_round_rect(hdc, prc.left, prc.top, pw, 23, 11,
                           act ? G.brAccentDim : G.brPillBg, act ? G.penAccentHi : G.penBorder);
            SetTextColor(hdc, act ? CLR_ACCENT_HI : CLR_TEXT);
            DrawTextW(hdc, wc.c_str(), -1, &prc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            G.hits.push_back({prc, HK_ONL_CAT, 0, cat});
            px += pw + 6;
        }

        int top = py + 36;
        G.content_top = top;
        if (G.online_loading) {
            SelectObject(hdc, G.fBody); SetTextColor(hdc, CLR_MUTED);
            RECT lr{CX, top + 60, CX + CW, top + 90};
            DrawTextW(hdc, TW(STR_ONL_LOADING).c_str(), -1, &lr, DT_CENTER | DT_SINGLELINE);
            G.content_h = H;
        } else if (G.online.empty()) {
            SelectObject(hdc, G.fBody); SetTextColor(hdc, CLR_MUTED);
            RECT lr{CX, top + 60, CX + CW, top + 90};
            DrawTextW(hdc, TW(STR_ONL_EMPTY).c_str(), -1, &lr, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            G.content_h = H;
        } else {
            int cols = std::max(1, CW / 224);
            int card_w = (CW - (cols - 1) * 14) / cols;
            int card_h = 224;
            for (size_t i = 0; i < G.online.size(); i++) {
                auto &it = G.online[i];
                int col = (int)i % cols, row = (int)i / cols;
                int x = CX + col * (card_w + 14);
                int y = top + row * (card_h + 14) - G.scroll_y;
                if (y + card_h < top || y > H) continue;

                if (!it->preview && !it->failed && !it->queued) {
                    it->queued = true;
                    enqueue_preview_job(G.online_gen.load(), it->uid, it->url, it->cache_path);
                }

                gdi_m3_surface(hdc, x, y, card_w, card_h, 20,
                               g_is_light ? Color(216, 255, 255, 255) : Color(194, 20, 23, 34),
                               g_is_light ? Color(26, 90, 30, 60)     : Color(22, 255, 255, 255), true);
                gdi_blit_strip(hdc, it->preview.get(), x + 10, y + 10, card_w - 20, 124, top, H);
                if (!it->preview) {
                    SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
                    RECT lr{x + 10, y + 10, x + card_w - 10, y + 134};
                    DrawTextW(hdc, TW(it->failed ? STR_ONL_UNAVAIL : STR_ONL_CARD_LOADING).c_str(), -1, &lr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
                }
                SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_TEXT);
                RECT tr{x + 12, y + 142, x + card_w - 12, y + 162};
                DrawTextW(hdc, utf8_to_wide(it->title).c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                std::wstring btnLbl = TW(G.replace_target_id.empty() ? STR_ONL_ADD : STR_ONL_REPLACE);
                draw_btn(hdc, {x + 12, y + 176, x + card_w - 92, y + 208}, btnLbl, true, HK_ONL_ADD, (int)i);
                draw_btn(hdc, {x + card_w - 86, y + 176, x + card_w - 50, y + 208}, L"★", false, HK_ONL_SAVE, (int)i);
                {
                    RECT dlrc{x + card_w - 44, y + 176, x + card_w - 12, y + 208};
                    draw_btn(hdc, dlrc, L"", false, HK_ONL_DL, (int)i);
                    draw_ui_icon(hdc, HK_ONL_DL, (REAL)(dlrc.left + dlrc.right) * 0.5f, (REAL)(dlrc.top + dlrc.bottom) * 0.5f, 13.0f, CLR_TEXT);
                }
            }
            int rows = ((int)G.online.size() + cols - 1) / cols;
            int my = top + rows * (card_h + 14) - G.scroll_y;
            if (G.online_src != SRC_CHIBI) {
                draw_btn(hdc, {CX + CW / 2 - 90, my, CX + CW / 2 + 90, my + 34}, TW(STR_ONL_LOAD_MORE), false, HK_ONL_MORE);
            }
            G.content_h = top + rows * (card_h + 14) + 56;
        }
    } else if (G.tab == TAB_SETTINGS) {
        SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
        RECT hr{CX, Y0 - G.scroll_y, CX + CW, Y0 + 30 - G.scroll_y};
        DrawTextW(hdc, TW(STR_NAV_SETTINGS).c_str(), -1, &hr, DT_LEFT | DT_SINGLELINE);
        SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
        RECT sr{CX, Y0 + 31 - G.scroll_y, CX + CW, Y0 + 49 - G.scroll_y};
        DrawTextW(hdc, TW(STR_SET_SUB_WIN).c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE);

        int y = Y0 + 66 - G.scroll_y;
        // Language Selector Row (opens native popup with all 10 languages!)
        {
            RECT lrc{CX, y, CX + CW, y + 64};
            bool hov = (G.hover_hit == (int)G.hits.size());
            Color bgc = g_is_light ? (hov ? Color(246, 255, 255, 255) : Color(214, 255, 255, 255))
                                   : (hov ? Color(220, 28, 32, 47)    : Color(188, 20, 23, 34));
            Color bdc = hov ? (g_is_light ? Color(90, 184, 41, 111) : Color(96, 255, 140, 194))
                            : (g_is_light ? Color(26, 90, 30, 60)   : Color(22, 255, 255, 255));
            gdi_m3_surface(hdc, lrc.left, lrc.top, CW, 64, 18, bgc, bdc, true);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_TEXT);
            RECT tr{CX + 18, y + 12, CX + CW - 180, y + 32};
            DrawTextW(hdc, TW(STR_SET_LANG).c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE);
            SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
            RECT dr{CX + 18, y + 34, CX + CW - 180, y + 53};
            DrawTextW(hdc, TW(STR_SET_LANG_SUB).c_str(), -1, &dr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            gdi_round_rect(hdc, CX + CW - 172, y + 16, 154, 32, 16, G.brAccentDim, G.penPink);
            SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_PINK);
            RECT vr{CX + CW - 168, y + 16, CX + CW - 22, y + 48};
            DrawTextW(hdc, (utf8_to_wide(g_lang_names[G.settings.lang]) + L"  ▾").c_str(), -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            G.hits.push_back({lrc, HK_SET_LANG, 0, ""});
            y += 72;
        }
        // Theme Selector Row (Dark / System / Light)
        {
            RECT trc{CX, y, CX + CW, y + 64};
            bool hov = (G.hover_hit == (int)G.hits.size());
            Color bgc = g_is_light ? (hov ? Color(246, 255, 255, 255) : Color(214, 255, 255, 255))
                                   : (hov ? Color(220, 28, 32, 47)    : Color(188, 20, 23, 34));
            Color bdc = hov ? (g_is_light ? Color(90, 184, 41, 111) : Color(96, 255, 140, 194))
                            : (g_is_light ? Color(26, 90, 30, 60)   : Color(22, 255, 255, 255));
            gdi_m3_surface(hdc, trc.left, trc.top, CW, 64, 18, bgc, bdc, true);
            SetBkMode(hdc, TRANSPARENT);
            SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_TEXT);
            RECT tr{CX + 18, y + 12, CX + CW - 180, y + 32};
            DrawTextW(hdc, TW(STR_SET_THEME).c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE);
            SelectObject(hdc, G.fSm); SetTextColor(hdc, CLR_MUTED);
            RECT dr{CX + 18, y + 34, CX + CW - 180, y + 53};
            DrawTextW(hdc, L"Material Design 3 (Sakura)", -1, &dr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
            std::wstring thName = TW(G.settings.theme == THEME_LIGHT ? STR_THEME_LIGHT
                                   : G.settings.theme == THEME_SYSTEM ? STR_THEME_SYS : STR_THEME_DARK);
            gdi_round_rect(hdc, CX + CW - 172, y + 16, 154, 32, 16, G.brAccentDim, G.penPink);
            SelectObject(hdc, G.fBold); SetTextColor(hdc, CLR_PINK);
            RECT vr{CX + CW - 168, y + 16, CX + CW - 22, y + 48};
            DrawTextW(hdc, (thName + L"  ▾").c_str(), -1, &vr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            G.hits.push_back({trc, HK_SET_THEME, 0, ""});
            y += 72;
        }
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_TRAY), TW(STR_SET_TRAY_SUB), G.settings.tray_enabled, HK_SET_TRAY, 0); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_MIN), TW(STR_SET_MIN_SUB), G.settings.start_minimized, HK_SET_MIN, 1); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_ONTOP), TW(STR_SET_ONTOP_SUB_WIN), G.settings.always_on_top, HK_SET_TOP, 2); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_IDLE),
                        TW(G.settings.always_on_top ? STR_SET_IDLE_DISABLED_SUB : STR_SET_IDLE_SUB),
                        G.settings.idle_mode && !G.settings.always_on_top, HK_SET_IDLE, 3, !G.settings.always_on_top); y += 72;
        if (G.settings.always_on_top) {
            draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_LOCKNEW), TW(STR_SET_LOCKNEW_SUB), G.settings.lock_new_gifs, HK_SET_LOCKNEW, 4); y += 72;
        }
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_SCROLL), TW(STR_SET_SCROLL_SUB), G.settings.scroll_resize, HK_SET_SCROLL, 5); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_RESTORE), TW(STR_SET_RESTORE_SUB), G.settings.restore_session, HK_SET_RESTORE, 6); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_AUTO_WIN), TW(STR_SET_AUTO_WIN_SUB), G.settings.autostart, HK_SET_AUTO, 7); y += 72;
        draw_toggle_row(hdc, CX, y, CW, TW(STR_SET_AUTO_UPDATE), TW(STR_SET_AUTO_UPDATE_SUB), G.settings.auto_update, HK_SET_AUTO_UPD, 8);
        G.content_h = y + G.scroll_y + 96;
    } else if (G.tab == TAB_ABOUT) {
        int cy = std::max(56, (H - 310) / 2);
        draw_sharp_logo(hdc, CX + (CW - 128) / 2, cy, 128);
        SelectObject(hdc, G.fTitle); SetTextColor(hdc, CLR_TEXT);
        RECT t{CX, cy + 144, CX + CW, cy + 176};
        DrawTextW(hdc, L"gifanima 2.10.3 (Windows)", -1, &t, DT_CENTER | DT_SINGLELINE);
        SelectObject(hdc, G.fBody); SetTextColor(hdc, CLR_MUTED);
        RECT d{CX + 40, cy + 184, CX + CW - 40, cy + 266};
        DrawTextW(hdc, TW(STR_ABOUT_DESC_WIN).c_str(), -1, &d, DT_CENTER | DT_WORDBREAK);
        RECT ghrc{CX + CW / 2 - 210, cy + 278, CX + CW / 2 + 26, cy + 318};
        draw_btn(hdc, ghrc, L"    " + TW(STR_ABOUT_OPEN_GITHUB), true, HK_GITHUB);
        draw_ui_icon(hdc, HK_GITHUB, (REAL)(ghrc.left + 22), (REAL)(ghrc.top + 20), 17.0f, CLR_TEXT_DARK);
        RECT urc{CX + CW / 2 + 38, cy + 278, CX + CW / 2 + 210, cy + 318};
        draw_btn(hdc, urc, L"    " + TW(STR_BTN_CHECK_UPDATE), false, HK_UPDATE);
        draw_ui_icon(hdc, HK_UPDATE, (REAL)(urc.left + 22), (REAL)(urc.top + 20), 15.0f, CLR_TEXT);
        G.content_h = H;
    }

    if (!G.toast_text.empty() && GetTickCount() < G.toast_until) {
        SelectObject(hdc, G.fBold);
        SIZE sz{}; GetTextExtentPoint32W(hdc, G.toast_text.c_str(), (int)G.toast_text.size(), &sz);
        int tw = sz.cx + 36, th = 36;
        int tx = SB_W + (W - SB_W - tw) / 2;
        int ty = H - 56;
        gdi_round_rect(hdc, tx, ty, tw, th, 18, G.brCard, G.penPink);
        SetTextColor(hdc, CLR_TEXT);
        RECT tr{tx, ty, tx + tw, ty + th};
        DrawTextW(hdc, G.toast_text.c_str(), -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    int bx = std::max(0, (int)paintRc.left);
    int by = std::max(0, (int)paintRc.top);
    int bw = std::min(W, (int)paintRc.right) - bx;
    int bh = std::min(H, (int)paintRc.bottom) - by;
    if (bw > 0 && bh > 0) {
        BitBlt(hdcOut, bx, by, bw, bh, hdc, bx, by, SRCCOPY);
    }
}

static void refresh_cardview() {
    if (G.launcher && IsWindowVisible(G.launcher)) {
        InvalidateRect(G.launcher, nullptr, FALSE);
    }
}

static void layout_native_controls() {
    if (!G.launcher) return;
    RECT rc; GetClientRect(G.launcher, &rc);
    int W = rc.right;
    const int SB_W = 236;
    int CX = SB_W + 28;
    int CW = std::max(100, W - SB_W - 56);
    int Y0 = 28;
    int py = Y0 + 56;
    int combo_w = 222;
    int search_w = std::max(80, CW - combo_w - 68);
    if (G.search_edit) {
        BOOL show = (G.tab == TAB_ONLINE);
        BOOL can_search = (G.online_src == SRC_SAFEBOORU || G.online_src == SRC_DANBOORU);
        EnableWindow(G.search_edit, can_search);
        if (show) SetWindowPos(G.search_edit, nullptr, CX + 14, py + 11, search_w, 20, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(G.search_edit, show ? SW_SHOW : SW_HIDE);
    }
    if (G.src_combo) {
        BOOL show = (G.tab == TAB_ONLINE);
        if (show) SetWindowPos(G.src_combo, nullptr, CX + CW - 48 - combo_w, py + 8, combo_w, 240, SWP_NOZORDER | SWP_NOACTIVATE);
        ShowWindow(G.src_combo, show ? SW_SHOW : SW_HIDE);
    }
}

static void switch_tab(LauncherTab t) {
    if (t != TAB_ONLINE && !G.replace_target_id.empty()) {
        G.replace_target_id.clear();
    }
    release_inactive_tab_previews(t);
    G.tab = t;
    G.scroll_y = 0;
    G.tab_anim_t = 0.0;
    G.tab_anim_start = GetTickCount();
    start_ui_anim_burst();
    if (t == TAB_ACTIVE) {
        if (G.overlays.empty()) ensure_mascot_loaded();
        else for (auto &ov : G.overlays) request_active_thumb(ov.get());
    } else if (t == TAB_LIBRARY) {
        load_library_async();
    } else if (t == TAB_ONLINE) {
        if (G.online.empty() && !G.online_loading) {
            start_online_fetch(G.online_src, G.online_cat, false);
        }
    }
    layout_native_controls();
    refresh_cardview();
}

static void start_launcher_anim_timer() {
    if (G.launcher && !G.launcher_anim_on) {
        G.orb_last_ms = GetTickCount64();
        SetTimer(G.launcher, TIMER_ANIM_GRID, 33, nullptr);
        G.launcher_anim_on = true;
    }
}

static void stop_launcher_anim_timer() {
    if (G.launcher && G.launcher_anim_on) {
        KillTimer(G.launcher, TIMER_ANIM_GRID);
        G.launcher_anim_on = false;
    }
}

static void hide_launcher_low_ram() {
    if (!G.launcher) return;
    stop_launcher_anim_timer();
    ShowWindow(G.launcher, SW_HIDE);
    release_inactive_tab_previews((LauncherTab)-1);
    G.hits.clear();
    G.free_backbuffer();
    trim_working_set();
}

static void show_launcher() {
    if (!G.launcher) return;
    ShowWindow(G.launcher, IsIconic(G.launcher) ? SW_RESTORE : SW_SHOWNORMAL);
    SetForegroundWindow(G.launcher);
    switch_tab(G.tab);
    start_launcher_anim_timer();
}

static void start_github_update_check(bool silent = false) {
    if (G.update_checking) return;
    G.update_checking = true;
    G.update_silent = silent;
    if (!silent) show_toast(TW(STR_UPD_CHECKING));
    std::thread([]() {
        std::vector<uint8_t> bytes;
        bool ok = http_get_bytes(APP_RELEASES_API, bytes, 1024 * 1024);
        std::string tag, html_url, asset_url, asset_name;
        if (ok) {
            std::string body(bytes.begin(), bytes.end());
            json_extract_str(body, "tag_name", tag);
            json_extract_str(body, "html_url", html_url);
            size_t ap = body.find("\"assets\"");
            if (ap != std::string::npos) {
                for (const auto &obj : json_split_objects(body, ap)) {
                    std::string nm, dl;
                    if (json_extract_str(obj, "name", nm) && json_extract_str(obj, "browser_download_url", dl)) {
                        if (nm.size() > 4 && lower_ascii(nm.substr(nm.size() - 4)) == ".exe") {
                            asset_name = nm;
                            asset_url = dl;
                            break;
                        }
                    }
                }
            }
        }
        HWND tgt = G.launcher_atomic.load();
        if (!G.quitting.load() && tgt) {
            auto *res = new std::tuple<bool, std::string, std::string, std::string, std::string>(ok, tag, html_url, asset_url, asset_name);
            if (!PostMessageW(tgt, WM_APP_UPDATE_RESULT, 0, (LPARAM)res)) delete res;
        }
    }).detach();
}

static void handle_hit_click(const App::Hit &h) {
    switch (h.kind) {
        case HK_SIDE_ADD:
        case HK_EMPTY_LOCAL: open_local_gif_dialog(); break;
        case HK_EMPTY_ONLINE: switch_tab(TAB_ONLINE); break;
        case HK_TAB_ACTIVE:   switch_tab(TAB_ACTIVE); break;
        case HK_TAB_LIBRARY:  switch_tab(TAB_LIBRARY); break;
        case HK_TAB_ONLINE:   switch_tab(TAB_ONLINE); break;
        case HK_TAB_SETTINGS: switch_tab(TAB_SETTINGS); break;
        case HK_TAB_ABOUT:    switch_tab(TAB_ABOUT); break;
        case HK_GITHUB:       open_github_url(); break;
        case HK_UPDATE:       start_github_update_check(false); break;
        case HK_HOME_UPD: {
            POINT pt; GetCursorPos(&pt);
            HMENU um = CreatePopupMenu();
            wchar_t vbuf[128];
            swprintf_s(vbuf, TW(STR_UPD_MENU_VER).c_str(), APP_VERSION_W);
            AppendMenuW(um, MF_STRING | MF_DISABLED | MF_GRAYED, 0, vbuf);
            AppendMenuW(um, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(um, MF_STRING, 701, TW(STR_UPD_CHECK_NOW).c_str());
            AppendMenuW(um, MF_STRING | (G.settings.auto_update ? MF_CHECKED : 0), 702, TW(STR_UPD_AUTO_LABEL).c_str());
            SetForegroundWindow(G.launcher);
            UINT sel = TrackPopupMenu(um, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, G.launcher, nullptr);
            DestroyMenu(um);
            if (sel == 701) {
                start_github_update_check(false);
            } else if (sel == 702) {
                G.settings.auto_update = !G.settings.auto_update;
                save_config();
                start_ui_anim_burst();
                refresh_cardview();
                if (G.settings.auto_update) start_github_update_check(false);
            }
            break;
        }
        case HK_QUIT:
            G.quitting = true;
            G.launcher_atomic = nullptr;
            save_config();
            update_tray(false);
            DestroyWindow(G.launcher);
            PostQuitMessage(0);
            break;
        case HK_ALL_PAUSE:
            G.all_paused = !G.all_paused;
            for (auto &o : G.overlays) schedule_overlay_timer(o.get());
            refresh_cardview();
            break;
        case HK_ALL_HIDE:
            G.all_hidden = !G.all_hidden;
            for (auto &o : G.overlays) { render_overlay(o.get(), true); schedule_overlay_timer(o.get()); }
            refresh_cardview();
            break;
        case HK_ALL_CENTER:
            for (auto &o : G.overlays) center_overlay(o.get());
            break;
        case HK_ALL_CLEAR: {
            if (G.ctx_menu.hwnd) DestroyWindow(G.ctx_menu.hwnd);
            std::vector<std::unique_ptr<OverlayItem>> batch;
            batch.swap(G.overlays);
            for (auto &doomed : batch) {
                if (doomed->hwnd && doomed->visible && !G.all_hidden && IsWindowVisible(doomed->hwnd)) {
                    doomed->removing = true;
                    doomed->anim_mode = OV_ANIM_DESPAWN;
                    doomed->anim_start_ms = GetTickCount64();
                    OverlayItem *raw = doomed.get();
                    G.despawning.push_back(std::move(doomed));
                    start_overlay_anim_timer(raw);
                } else {
                    destroy_overlay_wnd(doomed.get());
                }
            }
            G.all_paused = G.all_hidden = false;
            ensure_mascot_loaded();
            save_config();
            refresh_cardview();
            break;
        }
        case HK_ACT_PAUSE:
            if (h.index < (int)G.overlays.size()) {
                auto *ov = G.overlays[h.index].get();
                ov->paused = !ov->paused;
                schedule_overlay_timer(ov);
                schedule_save();
                refresh_cardview();
            }
            break;
        case HK_ACT_LOCK:
            if (h.index < (int)G.overlays.size()) {
                G.overlays[h.index]->locked = !G.overlays[h.index]->locked;
                schedule_save();
                refresh_cardview();
            }
            break;
        case HK_ACT_ONTOP:
            G.settings.always_on_top = !G.settings.always_on_top;
            G.desktop_is_fg = is_desktop_window(GetForegroundWindow());
            update_idle_state_win(GetForegroundWindow());
            apply_all_overlay_layers();
            save_config();
            show_toast(TW(G.settings.always_on_top ? STR_TOAST_MODE_TOP : STR_TOAST_MODE_DESK));
            refresh_cardview();
            break;
        case HK_ACT_REP:
            if (h.index < (int)G.overlays.size()) open_local_gif_dialog(G.overlays[h.index]->id);
            break;
        case HK_ACT_CENTER:
            if (h.index < (int)G.overlays.size()) center_overlay(G.overlays[h.index].get());
            break;
        case HK_ACT_DL:
            if (h.index < (int)G.overlays.size()) {
                auto *ov = G.overlays[h.index].get();
                std::wstring saved;
                if (save_file_to_downloads(ov->path, ov->name + L".gif", saved)) {
                    wchar_t msg[320];
                    swprintf_s(msg, TW(STR_TOAST_DL_PC_OK).c_str(), saved.c_str());
                    show_toast(msg);
                } else show_toast(TW(STR_TOAST_DL_PC_FAIL));
            }
            break;
        case HK_ACT_DEL:
            if (h.index < (int)G.overlays.size()) remove_overlay(G.overlays[h.index]->id);
            break;
        case HK_LIB_OPEN_DIR:
            ShellExecuteW(G.launcher, L"open", G.library_dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        case HK_LIB_ADD:
            if (h.index < (int)G.library.size()) {
                auto *ov = add_overlay(G.library[h.index]->path, G.library[h.index]->name, "local");
                if (ov) { create_overlay_window(ov); schedule_save(); show_toast(TW(STR_TOAST_ADDED)); refresh_cardview(); }
            }
            break;
        case HK_LIB_DL:
            if (h.index < (int)G.library.size()) {
                auto *li = G.library[h.index].get();
                std::wstring saved;
                if (save_file_to_downloads(li->path, li->name + L".gif", saved)) {
                    wchar_t msg[320];
                    swprintf_s(msg, TW(STR_TOAST_DL_PC_OK).c_str(), saved.c_str());
                    show_toast(msg);
                } else show_toast(TW(STR_TOAST_DL_PC_FAIL));
            }
            break;
        case HK_LIB_DEL:
            if (h.index < (int)G.library.size()) {
                const std::wstring &del_path = G.library[h.index]->path;
                bool in_use = false;
                for (auto &o : G.overlays) {
                    if (!o->removing && _wcsicmp(o->path.c_str(), del_path.c_str()) == 0) {
                        in_use = true;
                        break;
                    }
                }
                if (in_use) {
                    show_toast(TW(STR_TOAST_DEL_FAIL));
                } else if (DeleteFileW(del_path.c_str())) {
                    G.library.erase(G.library.begin() + h.index);
                    show_toast(TW(STR_TOAST_REMOVED_LIB));
                } else {
                    show_toast(TW(STR_TOAST_DEL_FAIL));
                }
                refresh_cardview();
            }
            break;
        case HK_ONL_CAT:
            start_online_fetch(G.online_src, h.str, false);
            break;
        case HK_ONL_REFRESH:
            start_online_fetch(G.online_src, G.online_cat, false);
            break;
        case HK_ONL_MORE:
            start_online_fetch(G.online_src, G.online_cat, true);
            break;
        case HK_ONL_ADD:
        case HK_ONL_SAVE:
        case HK_ONL_DL:
            if (h.index < (int)G.online.size()) {
                auto *it = G.online[h.index].get();
                int mode = (h.kind == HK_ONL_ADD) ? 0 : (h.kind == HK_ONL_SAVE ? 1 : 2);
                std::string dl_key = it->url + "|" + std::to_string(mode);
                if (!G.dl_inflight.insert(dl_key).second) {
                    show_toast(TW(STR_TOAST_DL_INFLIGHT));
                    break;
                }
                std::wstring cpath = it->cache_path;
                std::string url = it->url, title = it->title, sname = it->source_name;
                show_toast(TW(mode == 1 ? STR_TOAST_SAVING : STR_TOAST_DOWNLOADING));
                std::thread([dl_key, cpath, url, title, sname, mode]() {
                    bool ok = file_exists_w(cpath);
                    if (!ok) {
                        std::vector<uint8_t> d;
                        if (http_get_bytes(url, d) && is_gif_magic(d.data(), d.size())) {
                            FILE *fp = _wfopen(cpath.c_str(), L"wb");
                            if (fp) { fwrite(d.data(), 1, d.size(), fp); fclose(fp); ok = true; }
                        }
                    }
                    HWND tgt = G.launcher_atomic.load();
                    if (!G.quitting.load() && tgt) {
                        auto *dl = new std::tuple<bool, std::wstring, std::string, std::string, int, std::string>(ok, cpath, title, sname, mode, dl_key);
                        if (!PostMessageW(tgt, WM_APP_DL_DONE, 0, (LPARAM)dl)) delete dl;
                    }
                }).detach();
            }
            break;
        case HK_SET_LANG: {
            POINT pt; GetCursorPos(&pt);
            HMENU lm = CreatePopupMenu();
            for (int i = 0; i < LANG_COUNT; i++) {
                UINT fl = MF_STRING | ((int)G.settings.lang == i ? MF_CHECKED : 0);
                AppendMenuW(lm, fl, 500 + i, utf8_to_wide(g_lang_names[i]).c_str());
            }
            SetForegroundWindow(G.launcher);
            UINT sel = TrackPopupMenu(lm, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, G.launcher, nullptr);
            DestroyMenu(lm);
            if (sel >= 500 && sel < 500 + LANG_COUNT) {
                G.settings.lang = (AppLang)(sel - 500);
                save_config();
                show_toast(TW(STR_TOAST_LANG_CHANGED));
                refresh_cardview();
            }
            break;
        }
        case HK_SET_THEME: {
            POINT pt; GetCursorPos(&pt);
            HMENU tm = CreatePopupMenu();
            AppendMenuW(tm, MF_STRING | (G.settings.theme == THEME_DARK   ? MF_CHECKED : 0), 600, TW(STR_THEME_DARK).c_str());
            AppendMenuW(tm, MF_STRING | (G.settings.theme == THEME_SYSTEM ? MF_CHECKED : 0), 601, TW(STR_THEME_SYS).c_str());
            AppendMenuW(tm, MF_STRING | (G.settings.theme == THEME_LIGHT  ? MF_CHECKED : 0), 602, TW(STR_THEME_LIGHT).c_str());
            SetForegroundWindow(G.launcher);
            UINT sel = TrackPopupMenu(tm, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, G.launcher, nullptr);
            DestroyMenu(tm);
            if (sel >= 600 && sel <= 602) {
                G.settings.theme = (AppTheme)(sel - 600);
                apply_theme_now();
                save_config();
                refresh_cardview();
            }
            break;
        }
        case HK_SET_TRAY:
            G.settings.tray_enabled = !G.settings.tray_enabled;
            update_tray(G.settings.tray_enabled);
            save_config();
            show_toast(TW(G.settings.tray_enabled ? STR_TOAST_TRAY_ON : STR_TOAST_TRAY_OFF));
            start_ui_anim_burst();
            refresh_cardview();
            break;
        case HK_SET_MIN:     G.settings.start_minimized = !G.settings.start_minimized; save_config(); start_ui_anim_burst(); refresh_cardview(); break;
        case HK_SET_TOP:
            G.settings.always_on_top = !G.settings.always_on_top;
            G.desktop_is_fg = is_desktop_window(GetForegroundWindow());
            update_idle_state_win(GetForegroundWindow());
            apply_all_overlay_layers();
            save_config();
            show_toast(TW(G.settings.always_on_top ? STR_TOAST_MODE_TOP : STR_TOAST_MODE_DESK));
            start_ui_anim_burst();
            refresh_cardview();
            break;
        case HK_SET_IDLE:
            if (!G.settings.always_on_top) {
                G.settings.idle_mode = !G.settings.idle_mode;
                update_idle_state_win(GetForegroundWindow());
                save_config();
                start_ui_anim_burst();
                refresh_cardview();
            }
            break;
        case HK_SET_LOCKNEW: G.settings.lock_new_gifs = !G.settings.lock_new_gifs; save_config(); start_ui_anim_burst(); refresh_cardview(); break;
        case HK_SET_SCROLL:  G.settings.scroll_resize = !G.settings.scroll_resize; save_config(); start_ui_anim_burst(); refresh_cardview(); break;
        case HK_SET_RESTORE: G.settings.restore_session = !G.settings.restore_session; save_config(); start_ui_anim_burst(); refresh_cardview(); break;
        case HK_SET_AUTO:
            G.settings.autostart = !G.settings.autostart;
            apply_autostart(G.settings.autostart);
            save_config(); start_ui_anim_burst(); refresh_cardview();
            break;
        case HK_SET_AUTO_UPD:
            G.settings.auto_update = !G.settings.auto_update;
            save_config(); start_ui_anim_burst(); refresh_cardview();
            if (G.settings.auto_update) start_github_update_check(false);
            break;
        default: break;
    }
}

static LRESULT CALLBACK LauncherWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (WM_TASKBAR_CREATED != 0 && msg == WM_TASKBAR_CREATED) {
        G.tray_added = false;
        if (G.settings.tray_enabled) update_tray(true);
        return 0;
    }
    switch (msg) {
        case WM_CREATE: {
            BOOL dark = TRUE;
            DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

            // Owner-drawn dark ComboBox for online sources
            G.src_combo = CreateWindowExW(0, L"COMBOBOX", L"",
                                          WS_CHILD | CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS,
                                          0, 0, 234, 240, hwnd, (HMENU)3001, G.hInst, nullptr);
            SendMessageW(G.src_combo, WM_SETFONT, (WPARAM)G.fBody, TRUE);
            const wchar_t *srcs[] = {
                L"Safebooru (Chibi + Anime)",
                L"Danbooru (SFW Animado)",
                L"nekos.best (Reações & Dança)",
                L"OtakuGIFs (Comédia & Ação)",
                L"Kawaii.red (GIFs Anime)",
                L"Chibi Showcase (LofiBot)",
                L"PurrBot (Cute & Reações)",
                L"nekos.life (Reações GIF)"
            };
            for (auto *s : srcs) SendMessageW(G.src_combo, CB_ADDSTRING, 0, (LPARAM)s);
            SendMessageW(G.src_combo, CB_SETCURSEL, 0, 0);

            // Borderless dark search box (painted rounded container in paint_launcher!)
            G.search_edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL,
                                            0, 0, 400, 20, hwnd, (HMENU)3002, G.hInst, nullptr);
            SendMessageW(G.search_edit, WM_SETFONT, (WPARAM)G.fBody, TRUE);
            SendMessageW(G.search_edit, EM_SETCUEBANNER, TRUE, (LPARAM)TW(STR_ONL_SEARCH).c_str());

            // Periodic gentle z-order safeguard (keeps overlays safe after Win+D / Explorer restart)
            SetTimer(hwnd, TIMER_ZORDER, 1200, nullptr);
            return 0;
        }
        case WM_MEASUREITEM: {
            auto *mi = reinterpret_cast<MEASUREITEMSTRUCT *>(lp);
            if (mi && mi->CtlID == 3001) { mi->itemHeight = 24; return TRUE; }
            break;
        }
        case WM_DRAWITEM: {
            auto *di = reinterpret_cast<DRAWITEMSTRUCT *>(lp);
            if (di && di->CtlID == 3001) {
                bool sel = (di->itemState & ODS_SELECTED) != 0;
                FillRect(di->hDC, &di->rcItem, sel ? G.brAccentDim : G.brCard);
                if (di->itemID != (UINT)-1) {
                    wchar_t buf[128]{};
                    SendMessageW(di->hwndItem, CB_GETLBTEXT, di->itemID, (LPARAM)buf);
                    SetBkMode(di->hDC, TRANSPARENT);
                    SetTextColor(di->hDC, sel ? CLR_ACCENT_HI : CLR_TEXT);
                    SelectObject(di->hDC, G.fBody);
                    RECT tr = di->rcItem;
                    tr.left += 10;
                    DrawTextW(di->hDC, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                }
                return TRUE;
            }
            break;
        }
        case WM_CTLCOLOREDIT: {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, CLR_TEXT);
            SetBkColor(hdc, CLR_INPUT);
            return (LRESULT)G.brInput;
        }
        case WM_CTLCOLORLISTBOX: {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, CLR_TEXT);
            SetBkColor(hdc, CLR_CARD);
            return (LRESULT)G.brCard;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = (HDC)wp;
            SetTextColor(hdc, CLR_MUTED);
            SetBkColor(hdc, CLR_INPUT);
            return (LRESULT)G.brInput;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 3001 && HIWORD(wp) == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(G.src_combo, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel <= 7) {
                    auto cats = categories_for_src((OnlineSource)sel);
                    start_online_fetch((OnlineSource)sel, cats.empty() ? "dance" : cats[0], false);
                }
            }
            return 0;
        case WM_SETTINGCHANGE:
            if (G.settings.theme == THEME_SYSTEM) {
                apply_theme_now();
            }
            return 0;
        case WM_DPICHANGED: {
            refresh_dpi(hwnd);
            rebuild_fonts();
            auto *nr = reinterpret_cast<RECT *>(lp);
            if (nr) SetWindowPos(hwnd, nullptr, nr->left, nr->top, nr->right - nr->left, nr->bottom - nr->top, SWP_NOZORDER | SWP_NOACTIVATE);
            refresh_cardview();
            return 0;
        }
        case WM_APP_FOREGROUND: {
            HWND fg = (HWND)lp;
            if (!fg) fg = GetForegroundWindow();
            /* Do NOT flip desktop_is_fg when our own context menu or launcher takes focus while viewing desktop! */
            if (!is_our_window(fg)) {
                G.desktop_is_fg = is_desktop_window(fg);
                update_idle_state_win(fg);
                apply_all_overlay_layers();
            }
            return 0;
        }
        case WM_DISPLAYCHANGE: {
            int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
            int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
            int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
            int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
            if (vw < 100 || vh < 100) { vx = 0; vy = 0; vw = GetSystemMetrics(SM_CXSCREEN); vh = GetSystemMetrics(SM_CYSCREEN); }
            for (auto &ov : G.overlays) {
                ov->x = std::clamp(ov->x, vx - std::max(0, ov->surf_w - 48), vx + std::max(0, vw - 48));
                ov->y = std::clamp(ov->y, vy - std::max(0, ov->surf_h - 48), vy + std::max(0, vh - 48));
                render_overlay(ov.get(), true);
            }
            save_config();
            return 0;
        }
        case WM_SIZE:
            layout_native_controls();
            refresh_cardview();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            paint_launcher(hwnd, hdc, ps.rcPaint);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            if (G.dragging_card_slider >= 0 && G.dragging_card_slider < (int)G.overlays.size()) {
                for (const auto &h : G.hits) {
                    if (h.kind == HK_ACT_SLIDER && h.index == G.dragging_card_slider) {
                        double norm = std::clamp((double)(mx - h.rc.left) / (double)std::max(1L, h.rc.right - h.rc.left), 0.0, 1.0);
                        auto *ov = G.overlays[h.index].get();
                        ov->scale = 0.15 + norm * (3.5 - 0.15);
                        render_overlay(ov, false);
                        schedule_save();
                        refresh_cardview();
                        break;
                    }
                }
                return 0;
            }
            int hov = -1;
            POINT pt{mx, my};
            for (int i = 0; i < (int)G.hits.size(); i++) {
                if (PtInRect(&G.hits[i].rc, pt)) { hov = i; break; }
            }
            if (hov != G.hover_hit) {
                G.hover_hit = hov;
                refresh_cardview();
            }
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            for (const auto &h : G.hits) {
                if (PtInRect(&h.rc, pt)) {
                    if (h.kind == HK_ACT_SLIDER && h.index < (int)G.overlays.size()) {
                        G.dragging_card_slider = h.index;
                        SetCapture(hwnd);
                        double norm = std::clamp((double)(pt.x - h.rc.left) / (double)std::max(1L, h.rc.right - h.rc.left), 0.0, 1.0);
                        auto *ov = G.overlays[h.index].get();
                        ov->scale = 0.15 + norm * (3.5 - 0.15);
                        render_overlay(ov, false);
                        schedule_save();
                        refresh_cardview();
                    } else {
                        handle_hit_click(h);
                    }
                    return 0;
                }
            }
            return 0;
        }
        case WM_LBUTTONUP:
            if (G.dragging_card_slider >= 0) {
                G.dragging_card_slider = -1;
                ReleaseCapture();
            }
            return 0;
        case WM_CAPTURECHANGED:
            G.dragging_card_slider = -1;
            return 0;
        case WM_MOUSEWHEEL: {
            short delta = GET_WHEEL_DELTA_WPARAM(wp);
            RECT rc; GetClientRect(hwnd, &rc);
            int max_s = std::max(0, G.content_h - (int)rc.bottom);
            G.scroll_y = std::clamp(G.scroll_y - (delta > 0 ? 60 : -60), 0, max_s);
            refresh_cardview();
            return 0;
        }
        case WM_TIMER:
            if (wp == TIMER_UI_ANIM) {
                bool active = false;
                if (G.tab_anim_t < 1.0) {
                    G.tab_anim_t = std::clamp((double)(GetTickCount() - G.tab_anim_start) / 180.0, 0.0, 1.0);
                    if (G.tab_anim_t < 1.0) active = true;
                }
                bool targets[9] = {
                    G.settings.tray_enabled, G.settings.start_minimized, G.settings.always_on_top,
                    G.settings.idle_mode && !G.settings.always_on_top, G.settings.lock_new_gifs,
                    G.settings.scroll_resize, G.settings.restore_session, G.settings.autostart,
                    G.settings.auto_update
                };
                for (int i = 0; i < 9; i++) {
                    float tgt = targets[i] ? 1.0f : 0.0f;
                    if (!G.toggle_anim_init) { G.toggle_anim[i] = tgt; }
                    else {
                        float diff = tgt - G.toggle_anim[i];
                        if (fabsf(diff) > 0.01f) { G.toggle_anim[i] += diff * 0.28f; active = true; }
                        else G.toggle_anim[i] = tgt;
                    }
                }
                G.toggle_anim_init = true;
                InvalidateRect(hwnd, nullptr, FALSE);
                if (!active) { KillTimer(hwnd, TIMER_UI_ANIM); G.ui_anim_on = false; }
            } else if (wp == TIMER_SAVE) {
                KillTimer(hwnd, TIMER_SAVE);
                save_config();
            } else if (wp == TIMER_TOAST) {
                KillTimer(hwnd, TIMER_TOAST);
                G.toast_text.clear();
                refresh_cardview();
            } else if (wp == TIMER_ZORDER) {
                if (!G.overlays.empty()) {
                    HWND fg = GetForegroundWindow();
                    bool dfg = is_our_window(fg) ? G.desktop_is_fg : is_desktop_window(fg);
                    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
                    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
                    int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
                    int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
                    if (vw < 100 || vh < 100) { vx = 0; vy = 0; vw = GetSystemMetrics(SM_CXSCREEN); vh = GetSystemMetrics(SM_CYSCREEN); }
                    for (auto &ov : G.overlays) {
                        if (!ov->visible || G.all_hidden) continue;
                        if (!ov->hwnd || !IsWindow(ov->hwnd)) {
                            ov->hwnd = nullptr;
                            ov->free_dib();
                            create_overlay_window(ov.get());
                            continue;
                        }
                        int cx = std::clamp(ov->x, vx - std::max(0, ov->surf_w - 48), vx + std::max(0, vw - 48));
                        int cy = std::clamp(ov->y, vy - std::max(0, ov->surf_h - 48), vy + std::max(0, vh - 48));
                        if (cx != ov->x || cy != ov->y) {
                            ov->x = cx; ov->y = cy;
                            render_overlay(ov.get(), true);
                        }
                    }
                    if (dfg != G.desktop_is_fg) {
                        G.desktop_is_fg = dfg;
                        apply_all_overlay_layers();
                    } else if (G.settings.always_on_top) {
                        for (auto &ov : G.overlays) {
                            if (ov->hwnd && ov->visible && !G.all_hidden && !IsWindowVisible(ov->hwnd)) {
                                apply_overlay_layer(ov.get());
                            }
                        }
                    }
                }
            } else if (wp == TIMER_ANIM_GRID && IsWindowVisible(hwnd) && !IsIconic(hwnd)) {
                DWORD now = GetTickCount();
                ULONGLONG now64 = GetTickCount64();
                bool active_wnd = (GetForegroundWindow() == hwnd);
                bool dirty = false;
                if (active_wnd) {
                    double dt = (G.orb_last_ms > 0 && now64 >= G.orb_last_ms)
                        ? std::clamp((double)(now64 - G.orb_last_ms) / 1000.0, 0.0, 0.12)
                        : 0.033;
                    G.orb_last_ms = now64;
                    G.orb_t += dt * 0.95;
                    dirty = true;
                } else {
                    G.orb_last_ms = now64;
                }
                if (now - G.thumb_last_step_ms >= 90) {
                    G.thumb_last_step_ms = now;
                    if (G.tab == TAB_ACTIVE) {
                        if (G.overlays.empty() && G.mascot) dirty |= G.mascot->step(now);
                        else for (auto &ov : G.overlays) if (ov->thumb) dirty |= ov->thumb->step(now);
                    } else if (G.tab == TAB_LIBRARY) {
                        for (auto &li : G.library) if (li->preview) dirty |= li->preview->step(now);
                    } else if (G.tab == TAB_ONLINE) {
                        for (auto &it : G.online) if (it->preview) dirty |= it->preview->step(now);
                    }
                }
                if (dirty) InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_APP_ONLINE_DONE: {
            auto *res = reinterpret_cast<OnlineResult *>(lp);
            if (res && res->gen == G.online_gen.load()) {
                G.online_loading = false;
                std::set<std::string> existing;
                for (const auto &ex : G.online) existing.insert(ex->url);
                for (auto &p : res->items) {
                    if (!existing.insert(p.second).second) continue;
                    auto it = std::make_unique<OnlineItem>();
                    it->uid = G.seq++;
                    it->title = p.first;
                    it->url = p.second;
                    it->source_name = res->source_name;
                    it->cache_path = G.cache_dir + L"\\" + utf8_to_wide(sha1_like_hex(p.second)) + L".gif";
                    G.online.push_back(std::move(it));
                }
                refresh_cardview();
            }
            delete res;
            return 0;
        }
        case WM_APP_PREVIEW_DONE: {
            auto *res = reinterpret_cast<std::tuple<uint64_t, uint64_t, ThumbStrip *> *>(lp);
            if (res) {
                auto [gen, uid, strip] = *res;
                delete res;
                if (gen == G.online_gen.load() && G.tab == TAB_ONLINE && IsWindowVisible(hwnd)) {
                    bool placed = false;
                    for (auto &it : G.online) {
                        if (it->uid == uid) {
                            if (strip) {
                                it->preview.reset(strip);
                                it->loaded = true;
                                placed = true;
                            } else {
                                it->failed = true;
                            }
                            break;
                        }
                    }
                    if (!placed) delete strip;
                    refresh_cardview();
                } else {
                    delete strip;
                }
            }
            return 0;
        }
        case WM_APP_LIB_DONE: {
            auto *msg = reinterpret_cast<std::pair<uint64_t, std::vector<LibLoadedItem> *> *>(lp);
            if (msg) {
                uint64_t gen = msg->first;
                auto *list = msg->second;
                delete msg;
                if (gen == G.lib_gen.load() && G.tab == TAB_LIBRARY && IsWindowVisible(hwnd)) {
                    G.library.clear();
                    for (auto &e : *list) {
                        auto li = std::make_unique<LibraryItem>();
                        li->path = std::move(e.path);
                        li->name = std::move(e.name);
                        li->preview.reset(e.strip);
                        G.library.push_back(std::move(li));
                    }
                    G.library_loading = false;
                    G.library_loaded = true;
                    refresh_cardview();
                } else {
                    for (auto &e : *list) delete e.strip;
                }
                delete list;
            }
            return 0;
        }
        case WM_APP_ACTIVE_THUMB: {
            auto *p = reinterpret_cast<std::pair<std::string, ThumbStrip *> *>(lp);
            if (p) {
                OverlayItem *ov = find_overlay(p->first);
                if (ov && G.tab == TAB_ACTIVE && IsWindowVisible(hwnd)) {
                    if (p->second) ov->thumb.reset(p->second);
                    else ov->thumb_failed = true;
                    ov->thumb_loading = false;
                    refresh_cardview();
                } else {
                    delete p->second;
                    if (ov) ov->thumb_loading = false;
                }
                delete p;
            }
            return 0;
        }
        case WM_APP_UPDATE_RESULT: {
            auto *res = reinterpret_cast<std::tuple<bool, std::string, std::string, std::string, std::string> *>(lp);
            if (res) {
                bool silent = G.update_silent;
                G.update_silent = false;
                auto [ok, tag, html_url, asset_url, asset_name] = *res;
                delete res;
                if (!ok || tag.empty()) {
                    G.update_checking = false;
                    if (!silent) show_toast(TW(STR_UPD_FAIL));
                } else if (!is_newer_ver(tag, APP_VERSION_STR)) {
                    G.update_checking = false;
                    G.update_available = false;
                    if (!silent) {
                        wchar_t msg[256];
                        swprintf_s(msg, TW(STR_UPD_UP_TO_DATE).c_str(), APP_VERSION_W);
                        show_toast(msg);
                    }
                } else {
                    G.update_available = true;
                    refresh_cardview();
                    std::wstring verW = utf8_to_wide((!tag.empty() && (tag[0] == 'v' || tag[0] == 'V')) ? tag.substr(1) : tag);
                    if (!asset_url.empty() && !asset_name.empty()) {
                        wchar_t msg[256];
                        swprintf_s(msg, TW(STR_UPD_AVAILABLE).c_str(), verW.c_str());
                        show_toast(msg);
                        std::string dl_url = asset_url;
                        std::string dl_name = asset_name;
                        std::thread([dl_url, dl_name]() {
                            std::vector<uint8_t> data;
                            bool dlok = http_get_bytes(dl_url, data, 64 * 1024 * 1024);
                            std::wstring dst;
                            if (dlok) {
                                std::wstring tmp_dir = G.cache_dir;
                                mkdir_p_w(tmp_dir);
                                dst = tmp_dir + L"\\" + utf8_to_wide(dl_name);
                                FILE *fp = _wfopen(dst.c_str(), L"wb");
                                if (fp) { fwrite(data.data(), 1, data.size(), fp); fclose(fp); }
                                else dlok = false;
                            }
                            HWND tgt = G.launcher_atomic.load();
                            if (!G.quitting.load() && tgt) {
                                auto *u = new std::tuple<bool, std::string, std::wstring>(dlok, dl_name, dst);
                                if (!PostMessageW(tgt, WM_APP_UPDATE_DL, 0, (LPARAM)u)) delete u;
                            }
                        }).detach();
                    } else {
                        G.update_checking = false;
                        ShellExecuteW(G.launcher, L"open", utf8_to_wide(html_url.empty() ? "https://github.com/gifanima/gifanima/releases" : html_url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
            }
            return 0;
        }
        case WM_APP_UPDATE_DL: {
            G.update_checking = false;
            auto *u = reinterpret_cast<std::tuple<bool, std::string, std::wstring> *>(lp);
            if (u) {
                auto [ok, nm, dst] = *u;
                delete u;
                if (ok && file_exists_w(dst)) {
                    std::wstring saved;
                    if (save_file_with_dialog(dst, utf8_to_wide(nm), L"Executável\0*.exe\0Todos os Arquivos\0*.*\0", L"exe", saved)) {
                        wchar_t msg[320];
                        swprintf_s(msg, TW(STR_UPD_DONE).c_str(), saved.c_str());
                        show_toast(msg);
                    }
                    DeleteFileW(dst.c_str());
                } else {
                    show_toast(TW(STR_UPD_FAIL));
                }
            }
            return 0;
        }
        case WM_APP_DL_DONE: {
            auto *dl = reinterpret_cast<std::tuple<bool, std::wstring, std::string, std::string, int, std::string> *>(lp);
            if (dl) {
                auto [ok, cpath, title, sname, mode, dl_key] = *dl;
                delete dl;
                G.dl_inflight.erase(dl_key);
                if (!ok) {
                    show_toast(TW(STR_TOAST_DL_ERR));
                } else if (mode == 2) {
                    std::wstring saved;
                    if (save_file_to_downloads(cpath, utf8_to_wide(title) + L".gif", saved)) {
                        wchar_t msg[320];
                        swprintf_s(msg, TW(STR_TOAST_DL_PC_OK).c_str(), saved.c_str());
                        show_toast(msg);
                    } else {
                        show_toast(TW(STR_TOAST_DL_PC_FAIL));
                    }
                } else {
                    std::wstring lib_p;
                    if (!copy_to_library(cpath, utf8_to_wide(title) + L".gif", lib_p)) {
                        show_toast(TW(STR_TOAST_STATIC_IGNORED));
                    } else {
                        G.library_loaded = false;
                        if (mode == 0) {
                            if (!G.replace_target_id.empty()) {
                                OverlayItem *ov = find_overlay(G.replace_target_id);
                                G.replace_target_id.clear();
                                if (ov) replace_overlay_file(ov, lib_p, utf8_to_wide(title), sname);
                            } else {
                                OverlayItem *ov = add_overlay(lib_p, utf8_to_wide(title), sname);
                                if (ov) {
                                    create_overlay_window(ov);
                                    if (G.tab == TAB_ACTIVE && IsWindowVisible(hwnd)) request_active_thumb(ov);
                                    schedule_save();
                                    show_toast(TW(STR_TOAST_ADDED));
                                    refresh_cardview();
                                }
                            }
                        } else {
                            show_toast(TW(STR_TOAST_SAVED_LIB));
                        }
                    }
                }
            }
            return 0;
        }
        case WM_TRAYICON:
            if (lp == WM_LBUTTONUP) {
                if (IsWindowVisible(hwnd)) hide_launcher_low_ram();
                else show_launcher();
            } else if (lp == WM_RBUTTONUP) {
                POINT pt; GetCursorPos(&pt);
                HMENU m = CreatePopupMenu();
                AppendMenuW(m, MF_STRING, MT_OPEN, TW(STR_TRAY_OPEN).c_str());
                AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(m, MF_STRING | (G.settings.always_on_top ? MF_CHECKED : 0), MT_ON_TOP, TW(STR_TRAY_ONTOP).c_str());
                AppendMenuW(m, MF_STRING, MT_PAUSE_ALL, TW(G.all_paused ? STR_TRAY_RESUME_ALL : STR_TRAY_PAUSE_ALL).c_str());
                AppendMenuW(m, MF_STRING, MT_HIDE_ALL, TW(G.all_hidden ? STR_TRAY_SHOW_ALL : STR_TRAY_HIDE_ALL).c_str());
                AppendMenuW(m, MF_STRING, MT_CENTER_ALL, TW(STR_TRAY_CENTER_ALL).c_str());
                AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(m, MF_STRING, MT_QUIT, TW(STR_TRAY_QUIT).c_str());
                SetForegroundWindow(hwnd);
                UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
                DestroyMenu(m);
                if (cmd == MT_OPEN) show_launcher();
                else if (cmd == MT_ON_TOP) {
                    G.settings.always_on_top = !G.settings.always_on_top;
                    G.desktop_is_fg = is_desktop_window(GetForegroundWindow());
                    apply_all_overlay_layers();
                    save_config();
                    refresh_cardview();
                }
                else if (cmd == MT_PAUSE_ALL) { G.all_paused = !G.all_paused; for (auto &o : G.overlays) schedule_overlay_timer(o.get()); refresh_cardview(); }
                else if (cmd == MT_HIDE_ALL)  { G.all_hidden = !G.all_hidden; for (auto &o : G.overlays) { render_overlay(o.get(), true); schedule_overlay_timer(o.get()); } refresh_cardview(); }
                else if (cmd == MT_CENTER_ALL){ for (auto &o : G.overlays) center_overlay(o.get()); }
                else if (cmd == MT_QUIT) {
                    G.quitting = true;
                    G.launcher_atomic = nullptr;
                    if (G.ctx_menu.hwnd) { DestroyWindow(G.ctx_menu.hwnd); G.ctx_menu.hwnd = nullptr; }
                    for (auto &o : G.overlays) destroy_overlay_wnd(o.get());
                    for (auto &o : G.despawning) destroy_overlay_wnd(o.get());
                    save_config(); update_tray(false); DestroyWindow(hwnd); PostQuitMessage(0);
                }
            }
            return 0;
        case WM_APP_SHOW_LAUNCHER:
            show_launcher();
            return 0;
        case WM_CLOSE:
            if (!G.quitting && G.settings.tray_enabled) {
                hide_launcher_low_ram();
                return 0;
            }
            G.quitting = true;
            G.launcher_atomic = nullptr;
            save_config();
            update_tray(false);
            DestroyWindow(hwnd);
            PostQuitMessage(0);
            return 0;
        default: break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ---- WinMain ----
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR lpCmdLine, int) {
    G.hInst = hInst;
    WM_TASKBAR_CREATED = RegisterWindowMessageW(L"TaskbarCreated");

    HANDLE hMutex = CreateMutexW(nullptr, TRUE, L"Local\\gifanima_win_singleton");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(CLS_LAUNCHER, nullptr);
        if (existing) PostMessageW(existing, WM_APP_SHOW_LAUNCHER, 0, 0);
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    GdiplusStartupInput gi;
    GdiplusStartup(&G.gdiToken, &gi, nullptr);
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    init_paths();
    load_config();
    {
        bool initT[9] = {
            G.settings.tray_enabled, G.settings.start_minimized, G.settings.always_on_top,
            G.settings.idle_mode && !G.settings.always_on_top, G.settings.lock_new_gifs,
            G.settings.scroll_resize, G.settings.restore_session, G.settings.autostart,
            G.settings.auto_update
        };
        for (int i = 0; i < 9; i++) G.toggle_anim[i] = initT[i] ? 1.0f : 0.0f;
        G.toggle_anim_init = true;
    }
    apply_theme_now();

    // Load sharp 256x256 PNG logo for high-quality bicubic GDI+ rendering + crisp Win32 icons
    load_embedded_logo(hInst);
    G.hIcon     = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 256, 256, 0);
    G.hIconSm   = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 48, 48, 0);
    G.hIconTray = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 32, 32, 0);

    // Load embedded striking OFL display & UI fonts (Bricolage Grotesque + Plus Jakarta Sans)
    load_embedded_font(hInst, IDR_FONT_DISPLAY);
    load_embedded_font(hInst, IDR_FONT_UI_REG);
    load_embedded_font(hInst, IDR_FONT_UI_SEMI);
    refresh_dpi(nullptr);
    rebuild_fonts();

    WNDCLASSEXW wco{};
    wco.cbSize = sizeof(wco);
    wco.lpfnWndProc = OverlayWndProc;
    wco.hInstance = hInst;
    wco.lpszClassName = CLS_OVERLAY;
    wco.hCursor = LoadCursorW(nullptr, IDC_HAND);
    RegisterClassExW(&wco);

    WNDCLASSEXW wcs{};
    wcs.cbSize = sizeof(wcs);
    wcs.lpfnWndProc = SliderPopupProc;
    wcs.hInstance = hInst;
    wcs.lpszClassName = CLS_SLIDER;
    wcs.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wcs);

    WNDCLASSEXW wcm{};
    wcm.cbSize = sizeof(wcm);
    wcm.lpfnWndProc = CtxMenuProc;
    wcm.hInstance = hInst;
    wcm.lpszClassName = CLS_CTXMENU;
    wcm.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wcm);

    WNDCLASSEXW wcl{};
    wcl.cbSize = sizeof(wcl);
    wcl.lpfnWndProc = LauncherWndProc;
    wcl.hInstance = hInst;
    wcl.hIcon = G.hIcon;
    wcl.hIconSm = G.hIconSm;
    wcl.lpszClassName = CLS_LAUNCHER;
    wcl.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wcl);

    G.launcher = CreateWindowExW(0, CLS_LAUNCHER, L"gifanima",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 1060, 680,
                                 nullptr, nullptr, hInst, nullptr);
    G.launcher_atomic = G.launcher;
    refresh_dpi(G.launcher);
    rebuild_fonts();
    apply_theme_now();
    // Guarantee sharp taskbar & Alt-Tab icon on Windows 10/11
    SendMessageW(G.launcher, WM_SETICON, ICON_BIG, (LPARAM)G.hIcon);
    SendMessageW(G.launcher, WM_SETICON, ICON_SMALL, (LPARAM)G.hIconSm);
    G.desktop_is_fg = is_desktop_window(GetForegroundWindow());

    // Zero-CPU foreground hook for Win+D & Desktop vs Overlay mode
    G.fg_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
                                nullptr, ForegroundWinEventProc, 0, 0, WINEVENT_OUTOFCONTEXT);

    bool start_min = false;
    if (lpCmdLine && wcsstr(lpCmdLine, L"--minimized")) start_min = true;

    for (auto &ov : G.overlays) create_overlay_window(ov.get());
    update_tray(G.settings.tray_enabled);

    if (!start_min && !(G.settings.start_minimized && G.settings.tray_enabled)) {
        show_launcher();
    } else {
        trim_working_set();
    }

    if (G.settings.auto_update) {
        start_github_update_check(true);
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd == G.search_edit) {
            wchar_t q[256]{};
            GetWindowTextW(G.search_edit, q, 256);
            std::string q8 = trim_str(wide_to_utf8(q));
            OnlineSource target = (G.online_src == SRC_DANBOORU) ? SRC_DANBOORU : SRC_SAFEBOORU;
            if (!q8.empty()) start_online_fetch(target, q8, false);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (G.ctx_menu.hwnd) { DestroyWindow(G.ctx_menu.hwnd); G.ctx_menu.hwnd = nullptr; }
    if (G.fg_hook) { UnhookWinEvent(G.fg_hook); G.fg_hook = nullptr; }
    save_config();
    stop_preview_workers();
    close_http_session();
    G.launcher_atomic = nullptr;
    update_tray(false);
    release_inactive_tab_previews((LauncherTab)-1);
    for (auto &o : G.overlays) destroy_overlay_wnd(o.get());
    G.overlays.clear();
    G.online.clear();
    G.free_gdi_cache();
    if (G.fTitle) DeleteObject(G.fTitle);
    if (G.fSub)   DeleteObject(G.fSub);
    if (G.fBody)  DeleteObject(G.fBody);
    if (G.fBold)  DeleteObject(G.fBold);
    if (G.fSm)    DeleteObject(G.fSm);
    if (G.fMini)  DeleteObject(G.fMini);
    for (HANDLE fh : G.loaded_fonts) RemoveFontMemResourceEx(fh);
    G.loaded_fonts.clear();
    G.gdiplus_fonts.reset();
    for (int i = 0; i < 3; i++) G.orb_blobs[i].reset();
    G.logo_bmp.reset();
    if (G.logo_stream) { G.logo_stream->Release(); G.logo_stream = nullptr; }
    GdiplusShutdown(G.gdiToken);
    CoUninitialize();
    if (hMutex) CloseHandle(hMutex);
    return 0;
}
