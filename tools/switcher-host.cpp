// SPDX-License-Identifier: GPL-3.0-only
//
// Draws the switcher into pictures and checks it, with nothing on the screen, no hook and no key: the
// mod's source is compiled in, a list of made-up windows is laid out for a made-up monitor, and
// the panel is drawn into memory by the switcher's own code. What Windows draws around it on a
// real screen is painted here: the glass (blurred, frosted and tinted as bloom_look.h counts
// it) and, in place of the live previews, simple pictures with the place and strength DWM would
// be told. tools/switcher-host.sh builds it.
//
// Usage: switcher-host.exe --check          the checks; it ends with 1 when one failed
//        switcher-host.exe --time           how long a step of the choice takes to draw
//        switcher-host.exe <folder> [options]
//   --look default,glass         Bloom's themes (default: both)
//   --theme dark,light           (default: both)
//   --glass on,off               (default: both)
//   --scene a,b                  only these scenes (Scenes below)
//   --backdrop busy|hard         hard: white behind the dark theme and black behind the light one
//   --see 15..100                Bloom's glass transparency (default: 30)
// Pictures: <scene>-<look>-<theme>[-noglass].png, two pixels to a DIP unless the scene says else.

#include <windows.h>

#include <d2d1_1.h>
#include <dwmapi.h>

#include <vector>

#include "bloom_accent.h"

// DWM for the switcher's previews, which are not real here: how often it was told of one, which of
// those calls it refuses, how many it let go, and how often the panel asked to be painted for it.
struct {
    int told = 0, refuse = -1, dropped = 0, paints = 0;
} g_dwm;

HRESULT TellThumbnail(HTHUMBNAIL, const DWM_THUMBNAIL_PROPERTIES*) {
    return g_dwm.told++ == g_dwm.refuse ? E_INVALIDARG : S_OK;
}
HRESULT DropThumbnail(HTHUMBNAIL) {
    g_dwm.dropped++;
    return S_OK;
}
BOOL AskForPaint(HWND, const RECT*, BOOL) {
    g_dwm.paints++;
    return TRUE;
}

// The keyboard and the windows of the PC, which are left alone: the keys and the foreground are made up.
struct {
    bool down[256]{};
    std::vector<HWND> fronted;
    HWND hung = nullptr;
    int waits = 0;
} g_pc;

SHORT KeyState(int vk) {
    return g_pc.down[vk] ? SHORT(-0x8000) : SHORT(0);
}
HWND FrontWindow() {
    return g_pc.hung;
}
BOOL HungWindow(HWND w) {
    return w && w == g_pc.hung;
}
DWORD WindowThread(HWND w, DWORD* pid) {
    if (HungWindow(w) && !pid) return GetCurrentThreadId() + 1;
    return GetWindowThreadProcessId(w, pid);
}
ULONG_PTR ClassValue(HWND w, int index) {
    if (HungWindow(w)) return index == GCLP_HICON ? reinterpret_cast<ULONG_PTR>(&g_pc) : 0;
    return GetClassLongPtrW(w, index);
}
LRESULT AskWindow(HWND w, UINT msg, WPARAM wp, LPARAM lp, UINT flags, UINT wait, DWORD_PTR* out) {
    if (!HungWindow(w)) return SendMessageTimeoutW(w, msg, wp, lp, flags, wait, out);
    g_pc.waits++;
    return 0;
}
BOOL BringToFront(HWND w) {
    g_pc.fronted.push_back(w);
    return TRUE;
}
void SwitchTo(HWND w, BOOL) {
    BringToFront(w);
}
UINT GiveInput(UINT count, INPUT*, int) {
    return count;
}

// How many of the next drawings Windows takes the target back in.
int g_losses = 0;
HRESULT Lost() {
    return g_losses > 0 && g_losses-- ? D2DERR_RECREATE_TARGET : S_OK;
}

// A file of this program's own in place of Bloom's settings.
namespace bloom {
std::wstring MadeSettingsPath() {
    static const std::wstring path = [] {
        wchar_t folder[MAX_PATH], file[MAX_PATH];
        GetTempPathW(MAX_PATH, folder);
        GetTempFileNameW(folder, L"sw", 0, file);
        return std::wstring(file);
    }();
    return path;
}
}  // namespace bloom

#define DwmUpdateThumbnailProperties TellThumbnail
#define DwmUnregisterThumbnail DropThumbnail
#define InvalidateRect AskForPaint
#define GetAsyncKeyState KeyState
#define GetForegroundWindow FrontWindow
#define IsHungAppWindow HungWindow
#define GetWindowThreadProcessId WindowThread
#define GetClassLongPtrW ClassValue
#define SendMessageTimeoutW AskWindow
#define SetForegroundWindow BringToFront
#define SwitchToThisWindow SwitchTo
#define SendInput GiveInput
#define SettingsPath MadeSettingsPath
#define EndDraw() EndDraw(nullptr, nullptr) | Lost()
#include "../mod/bloom-alt-tab.wh.cpp"
#undef EndDraw

#include <cstdio>
#include <functional>
#include <thread>

// ---- the mod's runtime: settings are empty and nothing else works ---------------------------

BOOL PillRt_IsLogEnabled() {
    return FALSE;
}
void PillRt_Log(PCWSTR, va_list) {}
int PillRt_GetIntSetting(PCWSTR, va_list) {
    return 0;
}
PCWSTR PillRt_GetStringSetting(PCWSTR, va_list) {
    return L"";
}
void PillRt_FreeStringSetting(PCWSTR) {}
BOOL PillRt_SetFunctionHook(void*, void*, void**) {
    return FALSE;
}
BOOL PillRt_HookSymbols(HMODULE, const WH_SYMBOL_HOOK*, size_t, const WH_HOOK_SYMBOLS_OPTIONS*) {
    return FALSE;
}

namespace sw {

constexpr float kIconCorner = 14.f / 64;  // the rounding of the stand-in app icons

// ---- made-up windows ------------------------------------------------------------------------

enum class Kind { web, code, chat, music, files };

struct Made {
    PCWSTR title;
    Kind kind;
    SIZE size;  // 0: the window gives no preview
};

constexpr Made kMade[] = {
    {L"브라우저", Kind::web, {1600, 1000}},
    {L"billing.ts, 코드 편집기", Kind::code, {1600, 1000}},
    {L"로그 분석, Bloom", Kind::chat, {1600, 1000}},
    {L"음악", Kind::music, {1600, 1000}},
    {L"2026 하반기", Kind::files, {1280, 720}},
    {L"메모", Kind::web, {700, 1100}},
    {L"터미널", Kind::code, {1100, 700}},
    {L"메일", Kind::chat, {1920, 1040}},
};
constexpr PCWSTR kLong =
    L"여행 일정과 예산을 한 번에 정리하는 아주 긴 제목의 문서, 지난번에 고친 판, Travel plan and budget with a very "
    L"long "
    L"window title that never fits";

struct Scene {
    const char* name;
    Style mode;
    int count, selected;
    Titles titles = Titles::all;
    int size = 0;
    int hover = -1;
    int noPicture = -1;  // the window that gives no preview
    int longTitle = -1;
    float dpi = 192;
    SIZE work = {1600, 900};  // the monitor's work area in DIPs
};

constexpr Scene kScenes[] = {
    {.name = "frame", .mode = Style::previews, .count = 4, .selected = 1},
    {.name = "selected", .mode = Style::previews, .count = 4, .selected = 1, .titles = Titles::selected},
    {.name = "none", .mode = Style::previews, .count = 4, .selected = 1, .titles = Titles::none},
    {.name = "medium", .mode = Style::previews, .count = 4, .selected = 2, .titles = Titles::selected, .size = 1},
    {.name = "large", .mode = Style::previews, .count = 3, .selected = 0, .size = 2},
    {.name = "huge", .mode = Style::previews, .count = 2, .selected = 1, .titles = Titles::selected, .size = 3},
    {.name = "one", .mode = Style::previews, .count = 1, .selected = 0, .titles = Titles::selected},
    {.name = "two", .mode = Style::previews, .count = 2, .selected = 0},
    {.name = "twelve", .mode = Style::previews, .count = 12, .selected = 4, .size = 1},
    {.name = "paged", .mode = Style::previews, .count = 30, .selected = 25, .titles = Titles::selected, .size = 1},
    {.name = "hover", .mode = Style::previews, .count = 4, .selected = 1, .hover = 2},
    {.name = "hover-chosen",
     .mode = Style::previews,
     .count = 4,
     .selected = 1,
     .titles = Titles::selected,
     .hover = 1},
    {.name = "no-picture", .mode = Style::previews, .count = 4, .selected = 1, .noPicture = 2},
    {.name = "no-picture-chosen", .mode = Style::previews, .count = 4, .selected = 1, .noPicture = 1},
    {.name = "long", .mode = Style::previews, .count = 4, .selected = 1, .longTitle = 1},
    {.name = "long-under",
     .mode = Style::previews,
     .count = 3,
     .selected = 1,
     .titles = Titles::selected,
     .longTitle = 1},
    {.name = "dpi150", .mode = Style::previews, .count = 4, .selected = 1, .size = 1, .dpi = 144},
    {.name = "small",
     .mode = Style::previews,
     .count = 3,
     .selected = 1,
     .titles = Titles::selected,
     .size = 3,
     .work = {640, 312}},
    {.name = "icons", .mode = Style::icons, .count = 5, .selected = 1, .titles = Titles::selected, .size = 1},
    {.name = "icons-two", .mode = Style::icons, .count = 2, .selected = 0, .titles = Titles::selected},
    {.name = "icons-all", .mode = Style::icons, .count = 5, .selected = 1, .size = 1, .hover = 3},
    {.name = "icons-none", .mode = Style::icons, .count = 12, .selected = 5, .titles = Titles::none, .size = 2},
    {.name = "icons-huge", .mode = Style::icons, .count = 4, .selected = 2, .titles = Titles::selected, .size = 3},
    {.name = "icons-hover",
     .mode = Style::icons,
     .count = 5,
     .selected = 1,
     .titles = Titles::selected,
     .size = 1,
     .hover = 1},
};

struct Tile {
    uint32_t top, bottom;
    PCWSTR mark;
};

Tile TileOf(Kind kind) {
    switch (kind) {
        case Kind::web:
            return {0xFF6EA8F2, 0xFF5B8AC8, L"w"};
        case Kind::code:
            return {0xFF7F9BEF, 0xFF6880C4, L"{}"};
        case Kind::chat:
            return {0xFFF0997D, 0xFFC47E66, L"c"};
        case Kind::music:
            return {0xFF6FCF9A, 0xFF5BA97E, L"\u266A"};
        case Kind::files:
            break;
    }
    return {0xFFF3C969, 0xFFC7A556, L"f"};
}

// ---- a switcher without its window ------------------------------------------------------------

struct Request;
struct Checks;

// Reaches into the switcher (its friend) to open it on made-up windows. What looks at its
// insides is a member for that reason.
struct SwitcherHost {
    static bool Shoot(const Request& o, const Scene& scene, const std::string& name, bool dark, bool glass);
    static void CheckLayout(Checks& c, SIZE screen);
    static void CheckPresses(Checks& c);
    static void CheckRefusals(Checks& c);
    static void CheckQuickKeys(Checks& c);
    static void CheckScreen(Checks& c);
    static void CheckLosses(Checks& c);
    static void CheckWords(Checks& c);
    static int Time();

    Switcher s;

    ~SwitcherHost() { Close(); }

    void Close() {
        std::vector<Switcher::Thumbnail>().swap(s.thumbnails_);  // their ids are none of DWM's
        s.entries_.clear();
        s.Free();
    }

    void Lay(const Scene& scene) {
        s.options_ = {.style = scene.mode, .size = scene.size, .titles = scene.titles};
        s.entries_.clear();
        for (int i = 0; i < scene.count; i++) {
            const Made& made = kMade[i % ARRAYSIZE(kMade)];
            HWND handle = reinterpret_cast<HWND>(static_cast<INT_PTR>(-100 - i));  // of no window
            s.entries_.push_back({handle, i == scene.longTitle ? kLong : made.title, nullptr, nullptr});
        }
        s.selected_ = scene.selected;
        s.hover_ = scene.hover;
        float scale = scene.dpi / 96;
        RECT work{0, 0, std::lround(scene.work.cx * scale), std::lround(scene.work.cy * scale)};
        panel = s.Arrange(work, scene.dpi);
        s.PlaceCells();
    }

    bool Open(const Scene& scene, const BloomLook& look, bool dark, bool glass) {
        s.Dress(look, dark);
        s.frosted_ = glass;
        Lay(scene);
        if (!s.Make()) return false;
        Icons(scene);
        Picture(scene);
        return true;
    }

    void Icons(const Scene& scene) {
        for (int i = 0; i < scene.count; i++) {
            Tile tile = TileOf(kMade[i % ARRAYSIZE(kMade)].kind);
            Entry& e = s.entries_[i];
            if (s.Previews()) {
                e.icon = Icon(tile, s.NameIcon());
                e.big = Icon(tile, kFallbackIcon);
            } else {
                e.icon = Icon(tile, kIconSizes[scene.size]);
            }
        }
    }

    // The switcher's windows as far as closing it goes, none of them ever shown.
    void Windows(bool minimized) {
        s.hwnd_ = Hidden(WS_POPUP, nullptr);
        SetWindowPos(s.hwnd_, nullptr, 0, 0, panel.right - panel.left, panel.bottom - panel.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        s.shadow_ = Hidden(WS_POPUP, nullptr);
        s.before_ = Hidden(minimized ? WS_MINIMIZE : 0, HWND_MESSAGE);
        g_active = true;
        g_pc.fronted.clear();
    }
    static HWND Hidden(DWORD style, HWND parent) {
        return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"Static", L"", style, 0, 0, 0, 0, parent, nullptr,
                               nullptr, nullptr);
    }

    // The page's thumbnails, as ShowThumbnails would have them of DWM.
    void Picture(const Scene& scene) {
        s.thumbnails_.clear();
        if (!s.Previews()) return;
        for (size_t i = 0; i < s.cells_.size(); i++) {
            int index = s.first_ + static_cast<int>(i);
            Switcher::Thumbnail t;
            t.source = kMade[index % ARRAYSIZE(kMade)].size;
            t.id = index == scene.noPicture ? nullptr : reinterpret_cast<HTHUMBNAIL>(1);
            s.thumbnails_.push_back(t);
        }
        s.FitThumbnails();
    }

    // Moves the choice as Step does, but for what goes to a window.
    void Step(const Scene& scene) {
        s.selected_ = s.Stepped(1);
        if (s.selected_ < s.first_ || s.selected_ >= s.first_ + static_cast<int>(s.cells_.size())) {
            s.PlaceCells();
            Picture(scene);
        }
        s.FitThumbnails();
    }

    com_ptr<ID2D1Bitmap> Icon(const Tile& tile, float dips) {
        com_ptr<ID2D1BitmapRenderTarget> to;
        com_ptr<ID2D1Bitmap> bitmap;
        com_ptr<ID2D1SolidColorBrush> ink;
        if (FAILED(s.target_->CreateCompatibleRenderTarget({dips, dips}, to.put()))) return nullptr;
        const D2D1_GRADIENT_STOP stops[] = {{0, Color(tile.top)}, {1, Color(tile.bottom)}};
        com_ptr<ID2D1GradientStopCollection> colors;
        com_ptr<ID2D1LinearGradientBrush> fill;
        com_ptr<IDWriteTextFormat> font;
        to->CreateGradientStopCollection(stops, ARRAYSIZE(stops), colors.put());
        to->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, dips}), colors.get(), fill.put());
        to->CreateSolidColorBrush(Color(0xFF16181F), ink.put());
        s.dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                                    DWRITE_FONT_STRETCH_NORMAL, dips * 0.5f, L"", font.put());
        font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        to->BeginDraw();
        to->Clear(Color(0));
        to->FillRoundedRectangle({{0, 0, dips, dips}, dips * kIconCorner, dips * kIconCorner}, fill.get());
        to->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        to->DrawText(tile.mark, static_cast<UINT32>(wcslen(tile.mark)), font.get(), {0, 0, dips, dips * 0.94f},
                     ink.get());
        to->EndDraw();
        to->GetBitmap(bitmap.put());
        return bitmap;
    }

    // What stands for the live previews and lies over the panel's pixels as they do, then the close button.
    void DrawOver(const Scene& scene) {
        ID2D1DCRenderTarget* to = s.target_.get();
        to->BeginDraw();
        for (size_t i = 0; i < s.thumbnails_.size(); i++) {
            const Switcher::Thumbnail& t = s.thumbnails_[i];
            if (!t.id) continue;
            float k = 96 / s.dpi_;
            Window(kMade[(s.first_ + i) % ARRAYSIZE(kMade)].kind,
                   {t.dest.left * k, t.dest.top * k, t.dest.right * k, t.dest.bottom * k}, t.opacity / 255.f);
        }
        if (int at = scene.hover - s.first_; scene.hover >= 0 && at >= 0 && at < static_cast<int>(s.cells_.size())) {
            s.DrawButton(s.ButtonAt(at), scene.hover == scene.selected);
        }
        to->EndDraw();
    }

    // A window's picture in `r`: a page, code, a chat, a player or a folder.
    void Window(Kind kind, D2D1_RECT_F r, float opacity) {
        ID2D1DCRenderTarget* to = s.target_.get();
        com_ptr<ID2D1Layer> layer;
        com_ptr<ID2D1SolidColorBrush> ink;
        to->CreateLayer(layer.put());
        to->CreateSolidColorBrush(Color(0), ink.put());
        auto params = D2D1::LayerParameters(r, nullptr, D2D1_ANTIALIAS_MODE_ALIASED);
        params.opacity = opacity;
        to->PushLayer(params, layer.get());
        float w = r.right - r.left, pad = 13;
        auto box = [&](float x, float y, float width, float height, float corner, uint32_t color) {
            ink->SetColor(Color(color));
            to->FillRoundedRectangle({{x, y, x + width, y + height}, corner, corner}, ink.get());
        };
        auto lines = [&](float x, float y, float room, std::initializer_list<std::pair<float, uint32_t>> all) {
            for (auto [share, color] : all) {
                box(x, y, room * share, 5, 2.5f, color);
                y += 13;
            }
        };
        const uint32_t grounds[] = {0xFFECECF0, 0xFF1B1D27, 0xFF26262B, 0xFF402F48, 0xFF2F2F35};
        ink->SetColor(Color(grounds[static_cast<int>(kind)]));
        to->FillRectangle(r, ink.get());
        float x = r.left + pad, y = r.top + pad, room = w - 2 * pad, h = r.bottom - r.top;
        switch (kind) {
            case Kind::web:
                box(x, y, room, h * 0.36f, 6, 0xFFB4B7DE);
                lines(x, y + h * 0.36f + 10, room, {{0.72f, 0xFFA1A1AA}, {0.9f, 0xFFD0D0D6}});
                break;
            case Kind::code:
                lines(x, y, room,
                      {{0.3f, 0xFF7D9CF0},
                       {0.62f, 0xFF5B6078},
                       {0.48f, 0xFFC79AF0},
                       {0.6f, 0xFF5B6078},
                       {0.38f, 0xFF6FCF9A},
                       {0.55f, 0xFF5B6078},
                       {0.26f, 0xFFF3C969}});
                break;
            case Kind::chat:
                box(x + room * 0.48f, y, room * 0.52f, 16, 7, 0xFF45454D);
                lines(x, y + 26, room, {{0.82f, 0xFF8F8F98}, {0.74f, 0xFF6A6A73}, {0.4f, 0xFF6A6A73}});
                break;
            case Kind::music:
                box(x, y, room * 0.36f, h - 2 * pad, 8, 0xFFB27075);
                lines(x + room * 0.46f, y + 8, room * 0.54f, {{0.8f, 0xFFE4D9E2}, {0.5f, 0xFFA08FA6}});
                break;
            case Kind::files:
                for (int i = 0; i < 8; i++)
                    box(x + i % 4 * room / 4, y + i / 4 * h * 0.38f, room / 4 - 8, h * 0.3f, 5,
                        i % 5 == 2 ? 0xFF7D9CF0 : 0xFFD6B465);
                break;
        }
        to->PopLayer();
    }

    RECT panel{};
};

// ---- pictures -------------------------------------------------------------------------------

// A top-down 32 bit bitmap in memory, premultiplied, with a DC to draw on it.
struct Canvas {
    int width, height;
    uint32_t* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = nullptr;
    HGDIOBJ old = nullptr;

    Canvas(int w, int h) : width(w), height(h) {
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(bi.bmiHeader), w, -h, 1, 32, BI_RGB};
        void* memory = nullptr;
        dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &memory, nullptr, 0);
        bits = static_cast<uint32_t*>(memory);
        old = SelectObject(dc, dib);
    }
    Canvas(const Canvas&) = delete;
    ~Canvas() {
        SelectObject(dc, old);
        DeleteObject(dib);
        DeleteDC(dc);
    }
    uint32_t& At(int x, int y) { return bits[y * width + x]; }
    bool Bind(ID2D1DCRenderTarget* target) {
        RECT all{0, 0, width, height};
        return SUCCEEDED(target->BindDC(dc, &all));
    }
};

struct Rgb {
    float c[3];
};

uint32_t Opaque(const Rgb& v) {
    uint32_t out = 0xFF;
    for (float c : v.c) out = out << 8 | static_cast<uint32_t>(std::lround(std::clamp(c, 0.f, 255.f)));
    return out;
}

// A picture of the desktop behind the panel, from 0 to 1 both ways: hills of color, or one color.
Rgb Behind(float x, float y, bool hard, bool dark) {
    if (hard) return dark ? Rgb{{255, 255, 255}} : Rgb{{0, 0, 0}};
    Rgb v{};
    const float spots[][6] = {{0.12f, 0.2f, 0.35f, 60, 118, 150},
                              {0.85f, 0.15f, 0.3f, 196, 150, 110},
                              {0.5f, 0.75f, 0.35f, 52, 82, 92},
                              {0.95f, 0.9f, 0.3f, 120, 84, 128},
                              {0.1f, 0.95f, 0.3f, 74, 110, 86}};
    float all = 0.15f;
    v = {{all * 60, all * 70, all * 84}};
    for (auto& s : spots) {
        float d = std::hypot(x - s[0], y - s[1]) / s[2], k = std::exp(-d * d);
        all += k;
        for (int c = 0; c < 3; c++) v.c[c] += k * s[3 + c];
    }
    for (float& c : v.c) c /= all;
    // sharp stripes, to see that the glass blurs and thumbnails do not
    if (std::fmod(x * 9 + y * 5, 2.f) < 0.12f)
        for (float& c : v.c) c = c * 0.6f + 90;
    return v;
}

// `top`, premultiplied, over an opaque color.
uint32_t Laid(uint32_t top, uint32_t ground) {
    uint32_t left = 255 - (top >> 24), out = 0xFF;
    for (int shift = 16; shift >= 0; shift -= 8)
        out = out << 8 | std::min(255u, ((top >> shift) & 0xFF) + (((ground >> shift) & 0xFF) * left + 127) / 255);
    return out;
}

bool SavePng(Canvas& picture, const std::wstring& path) {
    com_ptr<IWICImagingFactory> wic;
    com_ptr<IWICStream> stream;
    com_ptr<IWICBitmapEncoder> encoder;
    com_ptr<IWICBitmapFrameEncode> frame;
    GUID format = GUID_WICPixelFormat32bppBGRA;
    return SUCCEEDED(
               CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put()))) &&
           SUCCEEDED(wic->CreateStream(stream.put())) &&
           SUCCEEDED(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
           SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put())) &&
           SUCCEEDED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache)) &&
           SUCCEEDED(encoder->CreateNewFrame(frame.put(), nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
           SUCCEEDED(frame->SetSize(picture.width, picture.height)) && SUCCEEDED(frame->SetPixelFormat(&format)) &&
           SUCCEEDED(frame->WritePixels(picture.height, picture.width * 4, picture.width * picture.height * 4,
                                        reinterpret_cast<BYTE*>(picture.bits))) &&
           SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}

// The blurred desktop under the panel, as the glass shows it: worked out on a coarse grid, as a wide blur has no
// detail.
struct GlassUnder {
    static constexpr int kGrid = 24;
    int across, down;
    std::vector<Rgb> cells;

    GlassUnder(int w, int h, const std::function<Rgb(float, float)>& behind, const bloom::Look& look)
        : across(w / kGrid + 2), down(h / kGrid + 2) {
        for (int y = 0; y < down; y++) {
            for (int x = 0; x < across; x++) {
                Rgb sum{};
                constexpr int kTaps = 6, kReach = 34;
                for (int v = -kTaps; v <= kTaps; v++)
                    for (int u = -kTaps; u <= kTaps; u++) {
                        Rgb one = behind(x * kGrid + u * kReach / 2.f, y * kGrid + v * kReach / 2.f);
                        for (int c = 0; c < 3; c++) sum.c[c] += one.c[c];
                    }
                for (float& c : sum.c) c /= (2 * kTaps + 1) * (2 * kTaps + 1);
                uint32_t frosted = bloom::Frosted(look, Opaque(sum));
                cells.push_back({{float(frosted >> 16 & 0xFF), float(frosted >> 8 & 0xFF), float(frosted & 0xFF)}});
            }
        }
    }
    uint32_t At(int x, int y) const {
        float fx = float(x) / kGrid, fy = float(y) / kGrid;
        int ix = int(fx), iy = int(fy);
        fx -= ix, fy -= iy;
        const Rgb *a = &cells[iy * across + ix], *b = a + across;
        Rgb out{};
        for (int c = 0; c < 3; c++)
            out.c[c] =
                (a[0].c[c] * (1 - fx) + a[1].c[c] * fx) * (1 - fy) + (b[0].c[c] * (1 - fx) + b[1].c[c] * fx) * fy;
        return Opaque(out);
    }
};

constexpr const char* kLookNames[] = {"default", "glass"};

BloomLook LookNamed(std::string_view name, int see = bloom::kOwnSee) {
    return {name == "glass" ? bloom::Style::kGlass : bloom::Style::kDefault, see};
}

struct Request {
    std::wstring folder;
    std::vector<std::string> looks{std::begin(kLookNames), std::end(kLookNames)}, themes{"dark", "light"},
        glass{"on", "off"}, scenes;
    int see = bloom::kOwnSee;
    bool hard = false;
};

bool SwitcherHost::Shoot(const Request& o, const Scene& scene, const std::string& name, bool dark, bool glass) {
    SwitcherHost host;
    if (!host.Open(scene, LookNamed(name, o.see), dark, glass)) return false;
    Switcher& s = host.s;
    const int w = host.panel.right - host.panel.left, h = host.panel.bottom - host.panel.top;
    const int margin = std::lround(40 * scene.dpi / 96), room = s.ShadowRoom();
    const int width = w + 2 * margin, height = h + 2 * margin;

    Canvas panel(w, h), shadow(w + 2 * room, h + 2 * room), out(width, height);
    if (!shadow.Bind(s.target_.get())) return false;
    s.DrawPanelShadow(room * 96 / scene.dpi);
    if (!panel.Bind(s.target_.get())) return false;
    s.Draw();
    host.DrawOver(scene);
    GdiFlush();

    auto behind = [&](float x, float y) { return Behind(x / width, y / height, o.hard, dark); };
    GlassUnder under(width, height, behind, s.seeThrough_);
    const float radius = s.look_->corner.sheet * scene.dpi / 96;
    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            uint32_t c = Opaque(behind(x, y));
            if (int sx = x - margin + room, sy = y - margin + room;
                sx >= 0 && sy >= 0 && sx < shadow.width && sy < shadow.height) {
                c = Laid(shadow.At(sx, sy), c);
            }
            if (int px = x - margin, py = y - margin; px >= 0 && py >= 0 && px < w && py < h) {
                if (glass) {
                    float qx = std::abs(px + 0.5f - w / 2.f) - w / 2.f + radius;
                    float qy = std::abs(py + 0.5f - h / 2.f) - h / 2.f + radius;
                    float past =
                        std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - radius;
                    float share = s.seeThrough_.haze * std::clamp(0.5f - past, 0.f, 1.f);
                    c = bloom::Over(bloom::Faded(under.At(x, y), share), c);
                }
                c = Laid(panel.At(px, py), c);
            }
            out.At(x, y) = c;
        }
    }
    std::string file = std::string(scene.name) + "-" + name + (dark ? "-dark" : "-light") + (glass ? "" : "-noglass");
    return SavePng(out, o.folder + L"\\" + std::wstring(file.begin(), file.end()) + L".png");
}

int Pictures(const Request& o) {
    CreateDirectoryW(o.folder.c_str(), nullptr);
    std::vector<std::function<bool()>> work;
    for (const Scene& scene : kScenes) {
        if (!o.scenes.empty() && std::find(o.scenes.begin(), o.scenes.end(), scene.name) == o.scenes.end()) continue;
        for (auto& look : o.looks)
            for (auto& theme : o.themes)
                for (auto& glass : o.glass)
                    work.push_back([&o, &scene, look, theme, glass] {
                        bool made = SwitcherHost::Shoot(o, scene, look, theme == "dark", glass == "on");
                        if (!made) printf("FAILED %s %s %s\n", scene.name, look.c_str(), theme.c_str());
                        return made;
                    });
    }
    std::atomic<size_t> next{0};
    std::atomic<int> failed{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < 4; i++)
        threads.emplace_back([&] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            for (size_t at; (at = next++) < work.size();) failed += !work[at]();
            CoUninitialize();
        });
    for (auto& t : threads) t.join();
    printf("%zu pictures, %d failed\n", work.size(), failed.load());
    return work.empty() ? 1 : failed.load();
}

// ---- checks ---------------------------------------------------------------------------------

struct Checks {
    int done = 0, failed = 0;
    void That(bool good, const char* what, const std::string& where) {
        done++;
        if (good) return;
        if (++failed <= 40) printf("FAILED %s: %s\n", what, where.c_str());
    }
};

bool Inside(const D2D1_RECT_F& in, const D2D1_RECT_F& out) {
    constexpr float kRounding = 0.51f;
    return in.left >= out.left - kRounding && in.top >= out.top - kRounding && in.right <= out.right + kRounding &&
           in.bottom <= out.bottom + kRounding;
}

// The layout for every look, kind, size and choice of names on a work area in DIPs, with each window chosen in turn.
void SwitcherHost::CheckLayout(Checks& c, SIZE screen) {
    for (const char* look : kLookNames) {
        for (Style mode : {Style::previews, Style::icons})
            for (Titles titles : {Titles::none, Titles::selected, Titles::all})
                for (int size = 0; size < 4; size++)
                    for (float dpi : {96.f, 144.f, 192.f})
                        for (int count : {1, 2, 4, 12, 30}) {
                            SwitcherHost host;
                            Switcher& s = host.s;
                            s.Dress(LookNamed(look), true);
                            std::string where = std::string(look) + (mode == Style::icons ? " icons" : " previews") +
                                                " names " + std::to_string(int(titles)) + " size " +
                                                std::to_string(size) + " dpi " + std::to_string(int(dpi)) + " of " +
                                                std::to_string(count) + " on " + std::to_string(screen.cx) + "x" +
                                                std::to_string(screen.cy);
                            RECT first{};
                            for (int chosen = 0; chosen < count; chosen++) {
                                Scene scene{.name = "",
                                            .mode = mode,
                                            .count = count,
                                            .selected = chosen,
                                            .titles = titles,
                                            .size = size,
                                            .dpi = dpi,
                                            .work = screen};
                                host.Lay(scene);
                                host.Picture(scene);
                                if (!chosen) first = host.panel;
                                c.That(EqualRect(&first, &host.panel), "the panel keeps its size and place", where);
                                c.That(host.panel.left >= 0 && host.panel.top >= 0 &&
                                           host.panel.right <= std::lround(screen.cx * dpi / 96) &&
                                           host.panel.bottom <= std::lround(screen.cy * dpi / 96),
                                       "the panel is on the monitor", where);
                                c.That(chosen >= s.first_ && chosen < s.first_ + int(s.cells_.size()),
                                       "the chosen window is on the page", where);
                                const D2D1_RECT_F panel{0, 0, s.width_, s.under_ > 0 ? s.under_ : s.height_};
                                const bool onRegion = s.SheetRegion() != nullptr;
                                if (!chosen) {
                                    c.That(onRegion == (std::string_view(look) == "default"),
                                           "only the default sheet has a region", where);
                                    c.That(s.CellsEdge() + kCellPad == 24 && s.cellRadius_ == s.look_->corner.row,
                                           "the pictures and the chosen cell follow the sheet", where);
                                    if (titles == Titles::selected)
                                        c.That(s.NameType() == s.look_->type.row.size && kUnderEnd == 14,
                                               "a single title uses the row type and inset", where);
                                }
                                const float gap = s.look_->size.regionGap;
                                const D2D1_RECT_F region{gap, gap, s.width_ - gap, s.regionEnd_};
                                c.That(!onRegion || Inside(region, panel), "the region is on the panel, above the name",
                                       where);
                                for (size_t i = 0; i < s.cells_.size(); i++) {
                                    const Switcher::Cell& cell = s.cells_[i];
                                    c.That(Inside(cell.at, panel), "a cell is on the panel, above the name under it",
                                           where);
                                    c.That(!onRegion || Inside(cell.at, region), "a cell is on its region", where);
                                    c.That(Inside(cell.picture, cell.at), "a picture is in its cell", where);
                                    float x = (cell.at.left + cell.at.right) / 2 * dpi / 96,
                                          y = (cell.at.top + cell.at.bottom) / 2 * dpi / 96;
                                    c.That(s.HitTest({std::lround(x), std::lround(y)}) == s.first_ + int(i),
                                           "a cell takes its own mouse", where);
                                    c.That(Inside(s.ButtonAt(i), cell.at), "the close button is in its cell", where);
                                    if (i) {
                                        const D2D1_RECT_F& before = s.cells_[i - 1].at;
                                        c.That(cell.at.left >= before.right || cell.at.top >= before.bottom,
                                               "cells lie apart", where);
                                    }
                                    if (mode == Style::previews) {
                                        const Switcher::Thumbnail& t = s.thumbnails_[i];
                                        float k = 96 / dpi;
                                        c.That(Inside({t.dest.left * k, t.dest.top * k, t.dest.right * k,
                                                       t.dest.bottom * k},
                                                      cell.picture),
                                               "a preview is in its box", where);
                                        c.That(t.dest.right - t.dest.left <= t.source.cx &&
                                                   t.dest.bottom - t.dest.top <= t.source.cy,
                                               "a preview is never enlarged", where);
                                        bool full = int(i) + s.first_ == chosen;
                                        c.That(!full || t.opacity == 255, "the chosen preview shows in full", where);
                                    }
                                }
                            }
                            c.That(s.NameType() >= 12, "names are 12 or larger", where);
                        }
    }
}

// A mouse button counts only where it went down: on the same window and on the same of its close button and the rest
// of its cell, whatever moves under the mouse meanwhile.
void SwitcherHost::CheckPresses(Checks& c) {
    auto at = [](const SwitcherHost& host, D2D1_POINT_2F p) {
        float scale = host.s.dpi_ / 96;
        return POINT{std::lround(p.x * scale), std::lround(p.y * scale)};
    };
    auto down = [](SwitcherHost& host, POINT pt, bool right) {
        host.s.Handle(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, 0, MAKELPARAM(pt.x, pt.y));
    };
    // A release delivered to the overlay has coordinates local to that window. Start the press
    // without a panel so that the checks never take the real mouse.
    {
        SwitcherHost host;
        Switcher& s = host.s;
        host.Lay({.name = "", .mode = Style::previews, .count = 4, .selected = 1, .dpi = 120});
        const auto b = s.ButtonAt(2);
        const POINT cross = at(host, {(b.left + b.right) / 2, (b.top + b.bottom) / 2});
        HWND target = Hidden(0, HWND_MESSAGE);
        s.entries_[2].hwnd = target;
        down(host, cross, false);
        s.hwnd_ = Hidden(WS_POPUP, nullptr);
        s.button_ = Hidden(WS_POPUP, s.hwnd_);
        SetWindowLongPtrW(s.button_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&s));
        constexpr UINT flags = SWP_NOACTIVATE | SWP_NOZORDER;
        SetWindowPos(s.hwnd_, nullptr, 50, -600, 1200, 300, flags);
        SetWindowPos(s.button_, nullptr, 50 + cross.x - 12, -600 + cross.y - 12, 24, 24, flags);
        Switcher::Proc(s.button_, WM_LBUTTONUP, 0, MAKELPARAM(12, 12));
        MSG msg{};
        c.That(target && PeekMessageW(&msg, target, WM_SYSCOMMAND, WM_SYSCOMMAND, PM_REMOVE) &&
                   msg.wParam == SC_CLOSE && !s.press_.window && s.IsOpen(),
               "the overlay closes the pressed window and leaves the panel open", "negative screen, 125%");
        s.Close();
        DestroyWindow(target);
    }
    for (const char* look : kLookNames)
        for (Style mode : {Style::previews, Style::icons})
            for (int size = 0; size < 4; size++)
                for (float dpi : {96.f, 120.f, 144.f, 192.f})
                    for (int count : {2, 5, 12})
                        for (int chosen = 0; chosen < count; chosen++) {
                            Scene scene{.name = "",
                                        .mode = mode,
                                        .count = count,
                                        .selected = chosen,
                                        .titles = Titles::none,
                                        .size = size,
                                        .dpi = dpi};
                            SwitcherHost host;
                            Switcher& s = host.s;
                            s.Dress(LookNamed(look), true);
                            host.Lay(scene);
                            std::string where = std::string(look) + (mode == Style::icons ? " icons" : " previews") +
                                                " size " + std::to_string(size) + " dpi " + std::to_string(int(dpi)) +
                                                ", " + std::to_string(chosen) + " of " + std::to_string(count);
                            const int shown = static_cast<int>(s.cells_.size());
                            auto middle = [&](int i) {
                                const D2D1_RECT_F b = s.ButtonAt(i);
                                return at(host, {(b.left + b.right) / 2, (b.top + b.bottom) / 2});
                            };
                            for (int i = 0; i < shown; i++) {
                                const D2D1_RECT_F& cell = s.cells_[i].at;
                                const POINT rest = at(host, {cell.left + 3, cell.bottom - 3});
                                const POINT cross = middle(i);
                                const HWND window = s.entries_[s.first_ + i].hwnd;
                                for (UINT cancel : {WM_CANCELMODE, WM_CAPTURECHANGED}) {
                                    down(host, cross, false);
                                    s.Handle(cancel, 0, 0);
                                    c.That(!s.Released(cross, false).window, "a cancelled cross cannot close", where);
                                }
                                down(host, cross, false);
                                s.Handle(WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(rest.x, rest.y));
                                c.That(!s.Released(cross, false).window, "dragging off the cross cancels it", where);
                                for (bool right : {false, true})
                                    for (POINT pt : {rest, cross}) {
                                        const bool button = pt.x == cross.x && pt.y == cross.y;
                                        const Switcher::Press own{window, button, right};
                                        const POINT other = button ? rest : cross;
                                        const POINT next = middle((i + 1) % shown);  // on another window
                                        down(host, pt, right);
                                        c.That(s.Released(pt, right) == own, "a click counts where it is made", where);
                                        c.That(!s.Released(pt, right).window, "a press counts once", where);
                                        down(host, pt, right);
                                        c.That(!s.Released(other, right).window,
                                               "between a close button and its cell nothing is clicked", where);
                                        down(host, pt, right);
                                        c.That(!s.Released(pt, !right).window, "one button's press is not the other's",
                                               where);
                                        if (shown > 1) {
                                            down(host, pt, right);
                                            c.That(!s.Released(next, right).window,
                                                   "between two windows nothing is clicked", where);
                                        }
                                        down(host, pt, right);
                                        s.Handle(WM_MOUSELEAVE, 0, 0);
                                        c.That(!s.Released(pt, right).window, "a press ends with the mouse gone",
                                               where);
                                        down(host, pt, right);
                                        s.PlaceCells();
                                        c.That(!s.Released(pt, right).window, "a press ends with the cells moving",
                                               where);
                                    }
                            }
                        }
}

// A preview DWM refuses is let go, so that the window's icon stands there from the next paint on, and the others stay.
void SwitcherHost::CheckRefusals(Checks& c) {
    for (const char* look : kLookNames)
        for (int refused = 0; refused < 4; refused++) {
            Scene scene{.name = "", .mode = Style::previews, .count = 4, .selected = 0, .size = 1};
            SwitcherHost host;
            Switcher& s = host.s;
            s.Dress(LookNamed(look), true);
            host.Lay(scene);
            host.Picture(scene);
            const std::string where = std::string(look) + ", call " + std::to_string(refused);
            g_dwm = {};
            s.SendThumbnails();
            s.SendThumbnails();
            c.That(g_dwm.told == 4 && !g_dwm.paints, "each preview is told of once", where);
            host.Step(scene);
            g_dwm = {.refuse = refused};
            s.SendThumbnails();
            const int moved = g_dwm.told, lost = refused < moved;
            c.That(std::count_if(s.thumbnails_.begin(), s.thumbnails_.end(), [](auto& t) { return !t.id; }) == lost &&
                       g_dwm.dropped == lost && g_dwm.paints == lost,
                   "a refused preview is let go and the panel painted for its icon", where);
            s.SendThumbnails();
            c.That(g_dwm.told == moved && g_dwm.paints == lost, "it is not asked for again", where);
        }
}

void CheckHungWindow(Checks& c) {
    g_pc.hung = reinterpret_cast<HWND>(&g_pc);
    HWND panel = reinterpret_cast<HWND>(&c);
    g_pc.waits = 0;
    std::chrono::steady_clock::duration budget = kIconWaitAll;
    HICON icon = WindowIcon(g_pc.hung, budget);
    Activate(panel, false);
    c.That(!g_pc.waits && icon == reinterpret_cast<HICON>(&g_pc) && g_pc.fronted == std::vector<HWND>{panel},
           "a hung foreground window is never asked to answer", "Alt+Tab");
    g_pc.hung = nullptr;
    g_pc.fronted.clear();
}

// The keys of a quick Alt+Tab, all pressed before there is a panel, count one by one until Alt takes the choice.
void SwitcherHost::CheckQuickKeys(Checks& c) {
    CheckHungWindow(c);
    constexpr int kNone = -1, kRow = -2, kMissed = 0;  // nothing chosen; a row further; Alt's release never seen
    const struct {
        const char* what;
        std::vector<int> keys;
        int chosen;
    } kPressed[] = {
        {"Tab", {VK_TAB, VK_MENU}, 1},
        {"Tab twice", {VK_TAB, VK_TAB, VK_MENU}, 2},
        {"Tab three times, Alt missed", {VK_TAB, VK_TAB, VK_TAB, kMissed}, 3},
        {"Tab, Left twice", {VK_TAB, VK_LEFT, VK_LEFT, VK_MENU}, 29},
        {"Tab, Down", {VK_TAB, VK_DOWN, VK_MENU}, kRow},
        {"Tab, Escape", {VK_TAB, VK_ESCAPE, VK_MENU}, kNone},
        {"Tab twice, Escape", {VK_TAB, VK_TAB, VK_ESCAPE, VK_MENU}, kNone},
        {"Tab, Enter, Tab", {VK_TAB, VK_RETURN, VK_TAB, VK_MENU}, 1},
    };
    g_uiThreadId = GetCurrentThreadId();
    for (bool window : {true, false})  // the messages come to the thread's window, or to the thread when it has none
        for (auto& pressed : kPressed) {
            g_uiWindow = window ? Hidden(0, HWND_MESSAGE) : nullptr;
            g_pc.down[VK_MENU] = true;
            for (int key : pressed.keys) {
                KBDLLHOOKSTRUCT k{.vkCode = static_cast<DWORD>(key)};
                if (key != kMissed) OnKey(key == VK_MENU ? WM_SYSKEYUP : WM_SYSKEYDOWN, k);
            }
            g_pc.down[VK_MENU] = false;
            SwitcherHost host;
            host.Lay({.name = "", .mode = Style::previews, .count = 30, .selected = 1});
            const bool taken = host.s.TakeWaiting();
            const int chosen = pressed.chosen == kRow ? (1 + host.s.Cols()) % 30 : pressed.chosen;
            c.That(taken == (chosen != kNone) && (!taken || host.s.selected_ == chosen),
                   "keys pressed before the panel is there count in their order", pressed.what);
            g_active = false;
            if (HWND w = g_uiWindow.exchange(nullptr)) DestroyWindow(w);
            for (MSG msg; PeekMessageW(&msg, nullptr, WM_APP, WM_APP + 100, PM_REMOVE);) {
            }
        }
    g_uiThreadId = 0;
}

// The switcher closes when the screen changes under it, with all its windows and with nothing switched.
void SwitcherHost::CheckScreen(Checks& c) {
    constexpr struct {
        const char* what;
        UINT msg;
        WPARAM wp;
        bool closes, minimized = false;
    } kChanges[] = {
        {"another scale", WM_DPICHANGED, MAKEWPARAM(144, 144), true},
        {"the scale it was laid out for", WM_DPICHANGED, MAKEWPARAM(192, 192), false},
        {"another resolution", WM_DISPLAYCHANGE, 32, true},
        {"another resolution, the window in front minimized", WM_DISPLAYCHANGE, 32, true, true},
    };
    for (auto& change : kChanges) {
        SwitcherHost host;
        Switcher& s = host.s;
        host.Open({.name = "", .mode = Style::previews, .count = 4, .selected = 1}, {}, true, true);
        host.Windows(change.minimized);
        const HWND panel = s.hwnd_, shadow = s.shadow_, before = s.before_;
        s.Handle(change.msg, change.wp, 0);
        c.That(s.hwnd_ == panel, "the panel stands while Windows still tells of the change", change.what);
        for (MSG msg; PeekMessageW(&msg, panel, WM_APP, WM_APP + 100, PM_REMOVE);) {
            s.Handle(msg.message, msg.wParam, msg.lParam);
        }
        c.That(s.IsOpen() != change.closes && g_active != change.closes, "it closes for another screen only",
               change.what);
        c.That(IsWindow(panel) != change.closes && IsWindow(shadow) != change.closes, "its windows go with it",
               change.what);
        const std::vector<HWND> back{before};
        c.That(g_pc.fronted == (change.closes && !change.minimized ? back : std::vector<HWND>{}),
               "the window that was in front comes back, and no other", change.what);
        s.Close();
        DestroyWindow(before);
    }
}

// A target that Windows takes back is made anew and all is drawn as before; the switcher closes when that one is lost
// as well.
void SwitcherHost::CheckLosses(Checks& c) {
    for (Style mode : {Style::previews, Style::icons}) {
        const Scene scene{.name = "", .mode = mode, .count = 4, .selected = 1};
        const std::string kind = mode == Style::icons ? "icons" : "previews";
        SwitcherHost host;
        Switcher& s = host.s;
        host.Open(scene, {.style = bloom::Style::kGlass}, true, true);
        const int room = s.ShadowRoom();
        const int w = host.panel.right - host.panel.left, h = host.panel.bottom - host.panel.top;
        auto check = [&](const char* what, int width, int height, auto&& draw) {
            const RECT rc{0, 0, width, height};
            auto shot = [&](int losses, bool& drawn) {
                Canvas canvas(width, height);
                g_losses = losses;
                g_dwm = {};
                drawn = s.DrawInto(canvas.dc, rc, draw);
                g_losses = 0;
                GdiFlush();
                return std::vector<uint32_t>(canvas.bits, canvas.bits + width * height);
            };
            const std::string where = kind + ", " + what;
            bool drawn = false;
            const auto whole = shot(0, drawn);
            c.That(drawn && !g_dwm.paints, "it is drawn at once", where);
            shot(1, drawn);
            c.That(drawn && g_dwm.paints == 1 && !s.entries_[0].icon,
                   "it is drawn on a new target, and the panel painted for its icons", where);
            host.Icons(scene);
            c.That(shot(0, drawn) == whole && drawn, "it looks the same on the new target", where);
            shot(2, drawn);
            c.That(!drawn, "two lost targets are too many", where);
            host.Icons(scene);
        };
        check("the panel", w, h, [&] { return s.Draw(); });
        check("the shadow", w + 2 * room, h + 2 * room, [&] { return s.DrawPanelShadow(room * 96 / s.dpi_); });
        for (int losses : {0, 1, 2}) {
            if (!s.target_) host.Open(scene, {.style = bloom::Style::kGlass}, true, true);
            host.Windows(false);
            const HWND panel = s.hwnd_, before = s.before_;
            s.buffered_ = SUCCEEDED(BufferedPaintInit());
            g_losses = losses;
            s.Paint();
            c.That(!g_losses, "each loss is met", kind);
            g_losses = 0;
            const bool closed = losses == 2;
            c.That(s.IsOpen() != closed && IsWindow(panel) != closed &&
                       g_pc.fronted == (closed ? std::vector<HWND>{before} : std::vector<HWND>{}),
                   "a panel that cannot be drawn closes, and no other does", kind);
            s.Close();
            DestroyWindow(before);
        }
    }
}

// Bloom's settings that cannot be read for a while leave the last glass, and are read as soon as they can be.
void CheckSettings(Checks& c) {
    const std::wstring path = bloom::SettingsPath();
    auto open = [&](DWORD how) { return CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, how, 0, nullptr); };
    // `time`: the file's, so that two writes in a row differ in it, or do not.
    auto write = [&](std::string_view text, DWORD time) {
        HANDLE file = open(CREATE_ALWAYS);
        DWORD done = 0;
        WriteFile(file, text.data(), static_cast<DWORD>(text.size()), &done, nullptr);
        const FILETIME at{0, 30000000 + time};
        SetFileTime(file, nullptr, nullptr, &at);
        CloseHandle(file);
    };
    auto current = [] { return CurrentBloomLook(bloom::Style::kGlass); };
    auto shows = [&](int see, const char* what) { c.That(current().see == see, "Bloom's glass is taken", what); };
    constexpr int own = bloom::kOwnSee;
    const std::string_view some = R"({"uiStyle":"dew","glassTransparency":45,"accent":"sky"})";
    write("{", 1);
    shows(own, "a part of a file, and none before");
    write(some, 1);
    shows(45, "the whole file, of the same time");
    const auto sky = bloom::ResolveAccent(L"sky", L"");
    c.That(sky && current().accent == *sky, "Bloom's accent is taken", "a complete file");
    write(R"({"glassTransparency":60})", 2);
    HANDLE held = open(OPEN_EXISTING);
    shows(45, "held by another program");
    c.That(sky && current().accent == *sky, "the accent stays", "held by another program");
    CloseHandle(held);
    shows(60, "let go again");
    c.That(current().accent == bloom::kDefaultAccent, "the accent returns to its default", "no accent");
    write(some.substr(0, some.size() / 2), 3);
    shows(60, "a part of a file");
    write("", 4);
    shows(60, "an empty file");
    write(R"({"uiStyle":"dew","glassTransparency":"x"})", 5);
    shows(own, "a value of the wrong kind");
    write(some, 6);
    shows(45, "a right one again");
    write(R"({"uiStyle":"dew"})", 7);
    shows(own, "none in the file");
    DeleteFileW(path.c_str());
    shows(own, "no file");
    write(some, 8);
    shows(45, "a file again");
    DeleteFileW(path.c_str());
}

// Every name reads on what is really behind it, whatever Bloom's glass transparency. Past bloom::kFrosted, where the
// window behind is to be seen, they keep their inks and less of their contrast; so does a name on a cell of clear
// glass, which is brighter than the glass round it.
void SwitcherHost::CheckWords(Checks& c) {
    for (const char* look : kLookNames)
        for (bool dark : {true, false})
            for (int see = bloom::kSeeLeast; see <= bloom::kSeeMost; see += 5) {
                SwitcherHost host;
                Switcher& s = host.s;
                s.Dress(LookNamed(look, see), dark);
                host.Lay({.name = "", .mode = Style::icons, .count = 4, .selected = 1, .titles = Titles::selected});
                const std::string where =
                    std::string(look) + (dark ? " dark" : " light") + " see " + std::to_string(see);
                c.That(!s.SheetRegion() || s.SheetRegion()->fill == s.look_->region.fill,
                       "a solid sheet ignores glass transparency", where);
                s.frosted_ = true;
                const auto& shown = s.Shown();
                const bool clear = see > bloom::kFrosted;
                const double least = clear ? bloom::kMarkContrast : bloom::kWordContrast;
                const double onCell = s.SheetRegion() ? least : clear ? 2.75 : 3.5;
                auto reads = [&](uint32_t ink, bloom::Fill plane, double limit) {
                    return bloom::LeastContrast(ink, shown, plane,
                                                s.SheetRegion() ? bloom::On::kRegion : bloom::On::kPanel) >= limit;
                };
                c.That(reads(s.NameInk(false), {}, least), "a name reads", where);
                c.That(reads(s.NameInk(false), bloom::Flat(shown.plane1), least), "a name reads under the mouse",
                       where);
                c.That(reads(s.NameInk(true), bloom::Flat(shown.selected), onCell), "the chosen name reads", where);
                c.That(bloom::LeastContrast(shown.text, shown, {}, bloom::On::kPanel) >= least,
                       "the name under the rows reads", where);
                auto changed = LookNamed(look, see);
                changed.accent = bloom::kAccentPresets[2].pair;
                s.Dress(changed, dark);
                c.That(s.ring_ == bloom::TonesFor(*s.look_, changed.accent).accent,
                       "a new accent reaches the outline without a change of theme", where);
            }
}

// Only the two message queues, no keyboard hook or switcher window.
DWORD WINAPI ReadyQueue(void* signal) {
    winrt::handle ready{signal};
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
    SetEvent(ready.get());
    while (!g_stopping && GetMessageW(&msg, nullptr, 0, 0) > 0 && msg.message != kStopUi) {
    }
    return 0;
}

void CheckThreads(Checks& c) {
    g_stopping = false;
    bool ready = StartThread(
        [](void* signal) -> DWORD {
            CloseHandle(signal);  // a hook that could not be installed
            return 1;
        },
        g_hookThread, g_hookThreadId);
    bool started = g_hookThread != nullptr;
    bool stopped = Stop();
    c.That(started && !ready && stopped && !g_hookThread, "a thread can exit before it is ready", "switcher");
    for (int i = 0; i < 3; ++i) {
        g_stopping = false;
        ready =
            StartThread(ReadyQueue, g_uiThread, g_uiThreadId) && StartThread(ReadyQueue, g_hookThread, g_hookThreadId);
        stopped = Stop();
        c.That(ready && stopped && !g_uiThread && !g_hookThread && !g_uiThreadId && !g_hookThreadId,
               "the two queues can start again after a stop", "switcher");
    }
    g_active = true;
    g_pc.down[VK_MENU] = true;
    c.That(!OnKey(WM_SYSKEYDOWN, KBDLLHOOKSTRUCT{.vkCode = VK_TAB}), "keys pass during shutdown", "switcher");
    g_pc.down[VK_MENU] = false;
    g_active = false;
}

int Check() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Checks c;
    int from = 0;
    auto count = [&] { return c.done - std::exchange(from, c.done); };
    SwitcherHost::CheckLayout(c, {1600, 900});
    int layout = count();
    // 1280x720, 1366x768 and 1024x600 at 200 %, and 1080x1920 the same, less a taskbar; and small ones at 100 %.
    for (SIZE screen :
         {SIZE{640, 312}, SIZE{683, 336}, SIZE{512, 252}, SIZE{540, 912}, SIZE{800, 552}, SIZE{1280, 672}})
        SwitcherHost::CheckLayout(c, screen);
    int small = count();
    SwitcherHost::CheckPresses(c);
    int presses = count();
    SwitcherHost::CheckRefusals(c);
    int refusals = count();
    SwitcherHost::CheckQuickKeys(c);
    int keys = count();
    SwitcherHost::CheckScreen(c);
    int screens = count();
    SwitcherHost::CheckLosses(c);
    int losses = count();
    CheckSettings(c);
    int settings = count();
    SwitcherHost::CheckWords(c);
    int words = count();
    CheckThreads(c);
    int threads = count();
    printf(
        "%d checks of the layout, %d on small screens, %d of presses, %d of refused previews, %d of quick keys, "
        "%d of a changed screen, %d of a lost target, %d of Bloom's settings, %d of the words, %d of threads, %d "
        "failed\n",
        layout, small, presses, refusals, keys, screens, losses, settings, words, threads, c.failed);
    return c.failed ? 1 : 0;
}

// How long the panel takes to draw anew for a step, in memory: the switcher's own part of it, without the pictures'
// stand-ins. The median and the least of 60 steps through 20 windows: the latter is what is left when nothing else
// runs.
int SwitcherHost::Time() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    LARGE_INTEGER tick;
    QueryPerformanceFrequency(&tick);
    for (const char* look : kLookNames)
        for (Style mode : {Style::previews, Style::icons})
            for (bool all : {false, true})
                for (float dpi : {96.f, 144.f}) {
                    Scene scene{.name = "",
                                .mode = mode,
                                .count = 20,
                                .selected = 0,
                                .titles = all ? Titles::all : Titles::selected,
                                .size = 1,
                                .dpi = dpi,
                                .work = dpi > 96 ? SIZE{2560, 1400} : SIZE{1920, 1040}};
                    SwitcherHost host;
                    if (!host.Open(scene, LookNamed(look), true, true)) return 1;
                    Canvas panel(host.panel.right - host.panel.left, host.panel.bottom - host.panel.top);
                    std::vector<double> times;
                    for (int i = 0; i < 60; i++) {
                        LARGE_INTEGER from, to;
                        QueryPerformanceCounter(&from);
                        host.Step(scene);
                        panel.Bind(host.s.target_.get());
                        host.s.Draw();
                        GdiFlush();
                        QueryPerformanceCounter(&to);
                        times.push_back(1000.0 * (to.QuadPart - from.QuadPart) / tick.QuadPart);
                    }
                    double opening = times[0];
                    std::sort(times.begin(), times.end());
                    printf("%-8s %-8s names %-8s %4dx%-4d  first %5.1f ms, step %5.1f ms, least %5.1f ms\n", look,
                           mode == Style::icons ? "icons" : "previews", all ? "all" : "selected", panel.width,
                           panel.height, opening, times[times.size() / 2], times.front());
                }
    CoUninitialize();
    return 0;
}

std::vector<std::string> Words(const std::string& list) {
    std::vector<std::string> out;
    for (size_t at = 0, end; at <= list.size(); at = end + 1) {
        end = std::min(list.find(',', at), list.size());
        out.push_back(list.substr(at, end - at));
    }
    return out;
}

}  // namespace sw

int main(int argc, char** argv) {
    using namespace sw;
    if (argc < 2) return printf("usage: switcher-host --check | --time | <folder> [options]\n"), 2;
    std::string what = argv[1];
    if (what == "--check") return Check();
    if (what == "--time") return SwitcherHost::Time();
    Request o{.folder = std::wstring(what.begin(), what.end())};
    for (int i = 2; i + 1 < argc; i += 2) {
        std::string name = argv[i], value = argv[i + 1];
        if (name == "--look")
            o.looks = Words(value);
        else if (name == "--theme")
            o.themes = Words(value);
        else if (name == "--glass")
            o.glass = Words(value);
        else if (name == "--scene")
            o.scenes = Words(value);
        else if (name == "--backdrop")
            o.hard = value == "hard";
        else if (name == "--see")
            o.see = atoi(value.c_str());
        else {
            return printf("unknown option %s\n", name.c_str()), 2;
        }
    }
    return Pictures(o);
}
