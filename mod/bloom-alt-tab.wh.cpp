// SPDX-License-Identifier: GPL-3.0-only
// ==WindhawkMod==
// @id              alt-tab-per-monitor
// @name            Alt+Tab per monitor
// @description     Alt+Tab on the monitor under the cursor, with that monitor's windows, in Windows' switcher or in a switcher of window previews or icons
// @version         1.2.1
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lole32 -loleaut32 -lversion -ld2d1 -ldwmapi -ldwrite -lgdi32 -lruntimeobject -lshcore -lshell32 -lshlwapi -luuid -luxtheme -lwindowscodecs -lcoremessaging
// ==/WindhawkMod==

// Windhawk reads the settings below line by line as YAML: never rewrapped.
// clang-format off
// ==WindhawkModSettings==
/*
- switcher:
  - style: windows
    $name: 표시 방식
    $description: Bloom 미리보기와 Bloom 아이콘은 이 애드온이 Bloom 모양으로 직접 그립니다. 관리자 권한 창이 앞에 있으면 Windows 기본으로 뜹니다
    $options:
    - windows: Windows 기본
    - previews: Bloom 미리보기
    - icons: Bloom 아이콘
  - iconSize: medium
    $name: 크기
    $description: Bloom 미리보기와 Bloom 아이콘에만 쓰입니다
    $options:
    - small: 작게
    - medium: 보통
    - large: 크게
    - huge: 아주 크게
  - titles: selected
    $name: 창 이름
    $description: Bloom 미리보기와 Bloom 아이콘에만 쓰입니다
    $options:
    - none: 보이지 않음
    - selected: 고른 창만
    - all: 모두
  $name: 전환기
- monitor:
  - altTabLocation: cursor
    $name: "Alt+Tab: 나타날 모니터"
    $options:
    - cursor: 커서가 있는 모니터
    - primary: 주 모니터
  - altTabWindows: cursorMonitor
    $name: "Alt+Tab: 보일 창"
    $options:
    - cursorMonitor: 커서가 있는 모니터의 창
    - allMonitors: 모든 모니터의 창
    - cursorMonitorExceptPrimary: 커서가 있는 모니터의 창, 주 모니터에서는 모든 창
  - winAltTabLocation: cursor
    $name: "Win+Alt+Tab: 나타날 모니터"
    $options:
    - cursor: 커서가 있는 모니터
    - primary: 주 모니터
  - winAltTabWindows: cursorMonitor
    $name: "Win+Alt+Tab: 보일 창"
    $options:
    - cursorMonitor: 커서가 있는 모니터의 창
    - allMonitors: 모든 모니터의 창
    - cursorMonitorExceptPrimary: 커서가 있는 모니터의 창, 주 모니터에서는 모든 창
  $name: 모니터
- pill:
  - theme: system
    $name: 테마
    $description: Bloom 미리보기와 Bloom 아이콘의 라이트, 다크 테마입니다. Bloom 애드온으로 쓰면 Bloom 테마를 따릅니다
    $options:
    - system: Windows 앱 테마
    - dark: 다크
    - light: 라이트
  - glass: true
    $name: 유리 효과
    $description: 켜면 전환기 판 뒤가 살짝 비치고, 끄면 테마 색으로 꽉 칠해집니다. Bloom 애드온으로 쓰면 Bloom의 유리 효과를 따릅니다
  - uiStyle: default
    $name: 스타일
    $description: Bloom 애드온으로 쓰면 Bloom의 스타일을 따릅니다
    $options:
    - default: 기본
    - dew: 글래스
  $name: 모양
*/
// ==/WindhawkModSettings==
// clang-format on

// The add-on's mod: the Windhawk mod "Alt+Tab per monitor" (alt-tab-per-monitor.wh.cpp,
// MIT, included below unchanged) and a switcher of the add-on's own that can stand in for
// Windows' switcher. The settings sit in groups so that Bloom draws a page for them; the
// included mod reads its four keys from the "monitor" group.
//
// The switcher: a low-level keyboard hook on a thread of its own takes Alt+Tab,
// Alt+Shift+Tab and Win+Alt+Tab (Ctrl+Alt+Tab stays Windows') and hands every key to a
// second thread that lists the windows, draws them and switches. While an elevated window
// is in front the hook gets no keys, and Windows' switcher comes as before. It shows the
// windows as live previews (DWM thumbnails) or as app icons, on a panel drawn on a see-through
// window over a glass that blurs what is behind (switcher-glass.h), in the order they were used. The
// window under the mouse has a close button. The look is Bloom's: its theme (기본 or
// 글래스) with the colors, lines, corners and margins of bloom_look.h, light or dark, in Segoe UI. It
// holds memory only while it is open (see Switcher), apart from the order of use (g_used).

#include <appmodel.h>
#include <d2d1_1.h>
#include <dwmapi.h>
#include <dwrite.h>
#include <propsys.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <uxtheme.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <winrt/Windows.Foundation.h>

#include "bloom_settings.h"
#include "switcher-glass.h"

// Included first so that the renaming below reaches only the mod's own code.
#include <windhawk_utils.h>

#define Wh_ModInit AltTabPerMonitor_ModInit
#define Wh_ModSettingsChanged AltTabPerMonitor_ModSettingsChanged
#define Wh_GetStringSetting MonitorSetting
PCWSTR MonitorSetting(PCWSTR name);
#include "alt-tab-per-monitor.wh.cpp"
#undef Wh_GetStringSetting
#undef Wh_ModSettingsChanged
#undef Wh_ModInit

// The included mod's keys live in the "monitor" group.
PCWSTR MonitorSetting(PCWSTR name) {
    return Wh_GetStringSetting(L"monitor.%s", name);
}

extern "C" IMAGE_DOS_HEADER __ImageBase;

namespace sw {

using winrt::com_ptr;

// ---- settings -------------------------------------------------------------------------

enum class Style { windows, previews, icons };
enum class Titles { none, selected, all };
enum class Theme { system, dark, light };

struct Options {
    Style style = Style::windows;
    int size = 1;  // small, medium, large, huge: the place in the tables below by "switcher.iconSize"
    Titles titles = Titles::selected;
    Theme theme = Theme::system;
    bool glass = true;
    bloom::Style look = bloom::Style::kDefault;  // Bloom's theme, "pill.uiStyle"
};

std::mutex g_optionsLock;
Options g_options;

bool Is(PCWSTR value, PCWSTR expected) {
    return wcscmp(value, expected) == 0;
}

Options ReadOptions() {
    Options o;
    PCWSTR v = Wh_GetStringSetting(L"switcher.style");
    o.style = Is(v, L"icons")      ? Style::icons
              : Is(v, L"previews") ? Style::previews
                                   : Style::windows;
    Wh_FreeStringSetting(v);
    v = Wh_GetStringSetting(L"switcher.iconSize");
    o.size = Is(v, L"small") ? 0 : Is(v, L"large") ? 2 : Is(v, L"huge") ? 3 : 1;
    Wh_FreeStringSetting(v);
    v = Wh_GetStringSetting(L"switcher.titles");
    o.titles = Is(v, L"none") ? Titles::none : Is(v, L"all") ? Titles::all : Titles::selected;
    Wh_FreeStringSetting(v);
    v = Wh_GetStringSetting(L"pill.theme");
    o.theme = Is(v, L"dark") ? Theme::dark : Is(v, L"light") ? Theme::light : Theme::system;
    Wh_FreeStringSetting(v);
    o.glass = Wh_GetIntSetting(L"pill.glass") != 0;
    v = Wh_GetStringSetting(L"pill.uiStyle");
    o.look = bloom::StyleOf(std::wstring_view(v));
    Wh_FreeStringSetting(v);
    return o;
}

Options CurrentOptions() {
    std::lock_guard lock(g_optionsLock);
    return g_options;
}

DWORD PersonalizeValue(PCWSTR name, DWORD fallback) {
    DWORD value = fallback, size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER,
                 L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", name,
                 RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value;
}

bool DarkTheme(Theme theme) {
    if (theme != Theme::system) return theme == Theme::dark;
    return PersonalizeValue(L"AppsUseLightTheme", 0) == 0;
}

// ---- Bloom's look ----------------------------------------------------------------------

// The appearance for one opening. Bloom supplies the style through pill.uiStyle; its file supplies
// the transparency and accent. Keep the last good pair if the file is being written, and try it again next time.
struct BloomLook {
    bloom::Style style = bloom::Style::kDefault;
    int see = bloom::kOwnSee, cards = bloom::kOwnCards;
    bloom::AccentPair accent = bloom::kDefaultAccent;
};

BloomLook CurrentBloomLook(bloom::Style style) {
    static bloom::PrefsFile file;  // switcher thread
    static BloomLook values;
    if (file.Changed()) {
        if (auto prefs = file.Read()) {
            values.see = prefs->see;
            values.cards = prefs->cards;
            values.accent = prefs->accent;
        }
    }
    values.style = style;
    return values;
}

// The first Windows (11 22H2) that draws a glass for a program's own window (ShowGlass). Below it the panel is solid.
constexpr DWORD kGlassBuild = 22621;

DWORD WindowsBuild() {
    static const DWORD build = [] {
        using Fn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
        RTL_OSVERSIONINFOW v{};
        v.dwOSVersionInfoSize = sizeof(v);
        auto ask = reinterpret_cast<Fn>(
            GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
        return ask && ask(&v) == 0 ? v.dwBuildNumber : 0ul;
    }();
    return build;
}

D2D1_COLOR_F Color(uint32_t argb) {
    return {((argb >> 16) & 0xFF) / 255.f, ((argb >> 8) & 0xFF) / 255.f, (argb & 0xFF) / 255.f,
            (argb >> 24) / 255.f};
}

// ---- the layout ------------------------------------------------------------------------

// All lengths are DIPs. By "switcher.iconSize": an icon, the height of the box a preview fits in (16:10), the type of a
// window's name and the icon beside it, and the close button on an icon's cell and on a preview.
constexpr float kIconSizes[] = {32, 48, 64, 96};
constexpr float kPreviewHeights[] = {104, 144, 192, 256}, kPreviewShape = 1.6f;
constexpr float kNameType[] = {12.5f, 12.5f, 14, 14.5f}, kNameIcon[] = {16, 16, 20, 24};
constexpr float kIconButton[] = {16, 18, 20, 22}, kPreviewButton[] = {20, 22, 24, 26};

// Between two cells, both ways, and round what is in one: a picture, or an icon.
constexpr float kCellGap = 6, kCellPad = 8, kIconPad = 10;
// A name's line is 4/3 of its type.
constexpr float kNameLine = 4.f / 3;
// Where the middle of capitals, figures and Hangul lies over the baseline, a part of the type's size. A font leaves
// more room over its letters than under them, so a name is placed by this and not by the middle of its line.
constexpr float kInkMiddle = 0.354f;
// Previews with every name shown: above and below the name's row, and how far in from the picture's sides it begins.
constexpr float kNameGap = 9, kNameEnd = 10, kNameInset = 2;
// Icons with every name shown: the name's place under the icon, and a cell as wide as about 140 DIPs are at 12.
constexpr float kIconNameGap = 8, kIconNameWidth = 140.f / 12, kIconNameInset = 6;
// The chosen window's name under the rows: above it, from their region or from the cells themselves, and from it to the
// panel's edge. With it the panel is at least kUnderRoom wide, so that a few small icons leave the name more room than
// their own width.
constexpr float kUnderGap = 12, kUnderCells = 16, kUnderEnd = 14, kUnderRoom = 260;
constexpr float kRing = 2;  // just inside the chosen cell
// The part of the work area that the columns and the rows of a page are counted in.
constexpr float kRoomWide = 0.9f, kRoomHigh = 0.8f;

// How strongly the pictures show of windows neither chosen nor under the mouse.
constexpr float kOtherPictures = 0.62f;
constexpr float kFallbackIcon = 48;  // in the box of a window that gives no preview
// The close button's inset from its corner, how much more than it shows it takes, and its cross.
constexpr float kButtonInset = 4, kPreviewButtonInset = 6, kButtonGrace = 2, kCrossArm = 0.4f, kCrossWidth = 1.5f;

// What the windows on a page are counted by (Switcher::Count) besides their cells: the panel's margins, over and under
// the name that stands under the rows, and more under a name in a preview's cell. A row and a page hold what these
// leave room for, and the panel then goes round them with its look's own margins. So a window's place, and the way to
// it, does not hang on the look.
constexpr float kCountEdge = 15, kCountUnder = 30, kCountName = 5;

// ---- windows to list -------------------------------------------------------------------

// A tool window (or one that never takes focus) not marked as an app window: never listed itself.
bool IsToolOnly(HWND w) {
    LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    return !(ex & WS_EX_APPWINDOW) && (ex & (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE));
}

bool IsAltTabWindow(HWND w, HWND self) {
    if (w == self || !IsWindowVisible(w) || IsToolOnly(w)) return false;
    bool app = GetWindowLongPtrW(w, GWL_EXSTYLE) & WS_EX_APPWINDOW;
    // Windows' rule: from the root owner down the visible last-active popups lands here. A visible popup that is
    // never listed itself (Unity's floating editor panels are tool windows) leaves its owner standing, so the app
    // still shows once.
    HWND walk = GetAncestor(w, GA_ROOTOWNER);
    for (HWND next; (next = GetLastActivePopup(walk)) != walk;) {
        if (IsWindowVisible(next)) {
            if (!IsToolOnly(next)) walk = next;
            break;
        }
        walk = next;
    }
    if (walk != w && !app) return false;
    DWORD cloaked = 0;  // other virtual desktops, suspended apps
    if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
        cloaked) {
        return false;
    }
    if (w == GetShellWindow()) return false;
    wchar_t name[32];
    if (GetClassNameW(w, name, ARRAYSIZE(name)) &&
        (Is(name, L"Progman") || Is(name, L"WorkerW") || Is(name, L"Shell_TrayWnd") ||
         Is(name, L"Shell_SecondaryTrayWnd"))) {
        return false;
    }
    return true;
}

// A minimized window counts on the monitor it comes back to.
HMONITOR WindowMonitor(HWND w) {
    WINDOWPLACEMENT p{sizeof(p)};
    if (IsIconic(w) && GetWindowPlacement(w, &p)) {
        return MonitorFromRect(&p.rcNormalPosition, MONITOR_DEFAULTTONEAREST);
    }
    return MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST);
}

struct Entry {
    HWND hwnd;
    std::wstring title;
    com_ptr<ID2D1Bitmap> icon;  // previews: the name's small icon
    com_ptr<ID2D1Bitmap> big;   // previews: in the box of a window without a thumbnail
};

// ---- the order windows were used in ------------------------------------------------------

// Windows' switcher lists the window used last first. Z order mostly says the same, but a
// window kept on top ("always on top") stays above every other one however long ago it was
// used, so in Z order it would always be offered first. The switcher's thread therefore
// notes each window that comes to the front (OnWindowEvent, from the time the switcher is
// on) and lists those first, newest first; a minimized one leaves the note and so goes to
// the back, as in Z order. Windows not seen in front since then follow in Z order.
// Dialogs and other owned windows count as their owner. This, a few handles, is all the
// switcher keeps while it is closed.
std::vector<HWND> g_used;  // newest first; touched on the switcher's thread only
constexpr size_t kUsedMax = 64;

HWND RootOwner(HWND w) {
    HWND root = GetAncestor(w, GA_ROOTOWNER);
    return root ? root : w;
}

void CALLBACK OnWindowEvent(HWINEVENTHOOK, DWORD event, HWND w, LONG object, LONG child, DWORD, DWORD) try {
    if (!w || object != OBJID_WINDOW || child != CHILDID_SELF) return;
    if (GetWindowThreadProcessId(w, nullptr) == GetCurrentThreadId()) return;  // the switcher
    HWND owner = RootOwner(w);
    std::erase(g_used, owner);
    if (event == EVENT_SYSTEM_FOREGROUND) {
        g_used.insert(g_used.begin(), owner);
        if (g_used.size() > kUsedMax) g_used.pop_back();
    }
} catch (...) {
    Wh_Log(L"could not remember the foreground window");
}

std::vector<Entry> ListWindows(bool win, HWND self) {
    POINT pt{};
    GetCursorPos(&pt);
    HMONITOR cursor = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    HMONITOR primary = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    WindowsToShow mode = win ? g_settings.winAltTabWindows : g_settings.altTabWindows;
    bool all = mode == WindowsToShow::allMonitors ||
               (mode == WindowsToShow::cursorMonitorExceptPrimary && cursor == primary);

    struct Listed {
        HWND window;
        size_t rank;
    };
    struct Ctx {
        HWND self;
        HMONITOR monitor;
        std::vector<Listed>* out;
    };
    std::vector<Listed> windows;
    Ctx ctx{self, all ? nullptr : cursor, &windows};
    // In Z order, minimized ones last.
    if (!EnumWindows(
            [](HWND w, LPARAM lp) -> BOOL {
                auto& c = *reinterpret_cast<Ctx*>(lp);
                if (!IsAltTabWindow(w, c.self)) return TRUE;
                if (c.monitor && WindowMonitor(w) != c.monitor) return TRUE;
                try {
                    c.out->push_back({w, 0});
                } catch (...) {
                    return FALSE;
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&ctx)))
        return {};
    // Then the ones used since the switcher is on, newest first. Sorted before the titles
    // are read, which may let window events through.
    std::erase_if(g_used, [](HWND w) { return !IsWindow(w); });
    // Owners may change or disappear during the sort; the comparator's order must not.
    for (auto& item : windows)
        item.rank = std::find(g_used.begin(), g_used.end(), RootOwner(item.window)) - g_used.begin();
    std::ranges::stable_sort(windows, {}, &Listed::rank);

    std::vector<Entry> out;
    out.reserve(windows.size());
    for (const auto& item : windows) {
        HWND w = item.window;
        wchar_t title[256];
        // Read from the window itself, never by asking: for a window of Explorer's own (a
        // folder window) GetWindowText sends WM_GETTEXT with no timeout, and one stuck on
        // a stalled network share would hold up the switcher.
        int n = InternalGetWindowText(w, title, ARRAYSIZE(title));
        out.push_back({w, std::wstring(title, std::max(n, 0)), nullptr, nullptr});
    }
    return out;
}

// ---- icons -----------------------------------------------------------------------------

// The shell's per-window keys (propkey.h), spelled out.
constexpr GUID kAppUserModelKeys = {
    0x9F4C2855, 0x9F79, 0x4B39, {0xA8, 0xD0, 0xE1, 0xD4, 0x2D, 0xE1, 0xD5, 0xF3}};
constexpr PROPERTYKEY kRelaunchIconResource{kAppUserModelKeys, 3};
constexpr PROPERTYKEY kAppUserModelId{kAppUserModelKeys, 5};

std::wstring StoreString(IPropertyStore* store, const PROPERTYKEY& key) {
    PROPVARIANT v;
    PropVariantInit(&v);
    std::wstring result;
    if (SUCCEEDED(store->GetValue(key, &v)) && v.vt == VT_LPWSTR && v.pwszVal) {
        result = v.pwszVal;
    }
    PropVariantClear(&v);
    return result;
}

// What a window's icon is looked up by, read once per window in an opening and only as
// far as a lookup got: the second size a preview draws of a window (its title's icon
// beside the one in a box without a thumbnail) asks the shell and the window's process
// nothing again. The window's own icon is not in here: its handle is the program's to
// replace at any time, so that one is asked for each time.
struct IconSource {
    bool keys = false, app = false, program = false;  // which of the three are read
    std::wstring relaunch;  // keys: the icon the window names for the taskbar
    std::wstring aumid;     // keys, then app: its app id, a framed app's from its frame
    std::wstring exe;       // program: its process's path
};

std::wstring ProcessPath(DWORD pid) {
    winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)};
    if (!process) return {};
    wchar_t path[MAX_PATH];
    DWORD size = ARRAYSIZE(path);
    std::wstring result;
    if (QueryFullProcessImageNameW(process.get(), 0, path, &size)) result.assign(path, size);
    return result;
}

// A packaged app in ApplicationFrameHost's frame: its id from the app's own window inside.
std::wstring FramedAppId(HWND frame) {
    wchar_t id[130]{};  // APPLICATION_USER_MODEL_ID_MAX_LENGTH
    EnumChildWindows(
        frame,
        [](HWND child, LPARAM lp) -> BOOL {
            wchar_t name[64];
            if (!GetClassNameW(child, name, ARRAYSIZE(name)) ||
                !Is(name, L"Windows.UI.Core.CoreWindow")) {
                return TRUE;
            }
            DWORD pid = 0;
            GetWindowThreadProcessId(child, &pid);
            HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!process) return TRUE;
            auto& aumid = *reinterpret_cast<decltype(id)*>(lp);
            UINT32 length = ARRAYSIZE(aumid);
            if (GetApplicationUserModelId(process, &length, aumid) != ERROR_SUCCESS) aumid[0] = 0;
            CloseHandle(process);
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&id));
    return id;
}

// How long an opening waits for windows to give their icons: for one of them, and for all together.
constexpr std::chrono::milliseconds kIconWait{20}, kIconWaitAll{40};

// A busy program (an editor in the middle of its work) answers late, and on a PC with no processor time to
// spare any program may: both questions share kIconWait, or what is left of the opening's time (`left`) when
// that is less, after which its class icon, or its program's, stands in.
HICON WindowIcon(HWND w, std::chrono::steady_clock::duration& left) {
    using namespace std::chrono;
    const auto from = steady_clock::now(), until = from + std::min<steady_clock::duration>(kIconWait, left);
    DWORD_PTR icon = 0;
    for (WPARAM kind : {ICON_BIG, ICON_SMALL2}) {
        auto wait = duration_cast<milliseconds>(until - steady_clock::now()).count();
        if (wait <= 0 || IsHungAppWindow(w)) break;
        if (!SendMessageTimeoutW(w, WM_GETICON, kind, 0, SMTO_ABORTIFHUNG, static_cast<UINT>(wait), &icon)) {
            icon = 0;
            break;
        }
        if (icon) break;
    }
    left -= steady_clock::now() - from;
    if (icon) return reinterpret_cast<HICON>(icon);
    if ((icon = GetClassLongPtrW(w, GCLP_HICON))) return reinterpret_cast<HICON>(icon);
    return reinterpret_cast<HICON>(GetClassLongPtrW(w, GCLP_HICONSM));
}

int IconWidth(HICON icon) {
    ICONINFO info{};
    if (!GetIconInfo(icon, &info)) return 0;
    BITMAP bm{};
    GetObjectW(info.hbmColor ? info.hbmColor : info.hbmMask, sizeof(bm), &bm);
    if (info.hbmColor) DeleteObject(info.hbmColor);
    if (info.hbmMask) DeleteObject(info.hbmMask);
    return bm.bmWidth;
}

// Processes whose windows are someone else's: their exe icon would be the wrong one.
bool IsHostProcess(const std::wstring& path) {
    PCWSTR name = PathFindFileNameW(path.c_str());
    for (PCWSTR host : {L"explorer.exe", L"ApplicationFrameHost.exe", L"rundll32.exe",
                        L"dllhost.exe", L"mmc.exe", L"java.exe", L"javaw.exe", L"python.exe",
                        L"pythonw.exe"}) {
        if (_wcsicmp(name, host) == 0) return true;
    }
    return false;
}

// Brings a window to the front. Explorer did not get the key itself (the hook did), so
// Windows may refuse it the foreground, which it gives to the program the last input came from:
// an empty mouse event, which moves and presses nothing, makes that this one. Where Windows
// still refuses, this thread joins the front window's input. That comes last, as it waits on
// the front window, and not when that one does not answer within 500 ms (a program that has
// stopped responding): taking the foreground while joined would wait on it, holding this thread.
void Activate(HWND w, bool alttab) {
    auto bring = [&] {
        if (alttab) {
            SwitchToThisWindow(w, TRUE);  // as Alt+Tab: restores it, then its last active popup
        } else {
            SetForegroundWindow(w);
        }
    };
    HWND front = GetForegroundWindow();
    INPUT nothing{INPUT_MOUSE};
    SendInput(1, &nothing, sizeof(nothing));
    bring();
    if (!front || front == w || GetForegroundWindow() != front) return;
    DWORD me = GetCurrentThreadId(), theirs = GetWindowThreadProcessId(front, nullptr);
    if (!theirs || theirs == me || IsHungAppWindow(front) ||
        !SendMessageTimeoutW(front, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 500, nullptr) || GetForegroundWindow() != front ||
        !AttachThreadInput(me, theirs, TRUE)) {
        return;
    }
    bring();
    AttachThreadInput(me, theirs, FALSE);
}

// The parts of an opening or a switch, timed from the message that asked for it: a slow one leaves a line in
// the log that tells where the time went.
class Parts {
public:
    void Done(PCWSTR part) {
        DWORD now = GetTickCount();
        text_ += std::wstring(L", ") + part + L' ' + std::to_wstring(now - last_);
        last_ = now;
    }
    ~Parts() {
        constexpr DWORD kSlowMs = 150;
        if (last_ - from_ >= kSlowMs) Wh_Log(L"slow: %u ms%s", last_ - from_, text_.c_str());
    }

private:
    DWORD from_ = static_cast<DWORD>(GetMessageTime()), last_ = from_;
    std::wstring text_;
};

// ---- drawing ---------------------------------------------------------------------------

// A rectangle moved out by `by` on every side (in, when negative).
D2D1_RECT_F Grown(const D2D1_RECT_F& r, float by) {
    return {r.left - by, r.top - by, r.right + by, r.bottom + by};
}

// A rounded rectangle whose corners are superellipse arcs (exponent 2.5 over 1.2 r), the
// continuous-curvature corner Bloom draws (SmoothBorder), closely enough at these sizes.
com_ptr<ID2D1PathGeometry> Squircle(ID2D1Factory* factory, D2D1_RECT_F r, float radius) {
    com_ptr<ID2D1PathGeometry> path;
    com_ptr<ID2D1GeometrySink> sink;
    if (FAILED(factory->CreatePathGeometry(path.put())) || FAILED(path->Open(sink.put()))) {
        return nullptr;
    }
    float a = std::min({radius * 1.2f, (r.right - r.left) / 2, (r.bottom - r.top) / 2});
    constexpr int kSteps = 12;
    constexpr float kExponent = 2 / 2.5f;
    // Corner centers and the quadrant each one sweeps, clockwise from the top left.
    const struct {
        float cx, cy, sx, sy;
        bool swap;
    } corners[] = {
        {r.left + a, r.top + a, -1, -1, false},
        {r.right - a, r.top + a, 1, -1, true},
        {r.right - a, r.bottom - a, 1, 1, false},
        {r.left + a, r.bottom - a, -1, 1, true},
    };
    bool first = true;
    for (const auto& c : corners) {
        for (int i = 0; i <= kSteps; i++) {
            // t = 0 is on the side edge, t = pi/2 on the top or bottom edge; the top
            // right and bottom left corners run from the latter to the former.
            // cos(pi/2) comes out a hair below zero in float, and pow of a negative
            // number is NaN, which would void the whole shape.
            float t = (c.swap ? kSteps - i : i) * 1.5707964f / kSteps;
            D2D1_POINT_2F p{
                c.cx + c.sx * a * std::pow(std::max(0.f, std::cos(t)), kExponent),
                c.cy + c.sy * a * std::pow(std::max(0.f, std::sin(t)), kExponent)};
            if (first) {
                sink->BeginFigure(p, D2D1_FIGURE_BEGIN_FILLED);
                first = false;
            } else {
                sink->AddLine(p);
            }
        }
    }
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    sink->Close();
    return path;
}

// Everything the switcher draws with exists only while it is open: the window, the
// Direct2D software target, the text and imaging factories, the icons, the corner shapes,
// the close button's bitmap and the thread's buffered painting (whose buffer is as large
// as the panel) are made on Alt+Tab and let go when it closes. Nothing is kept between
// openings and no timer runs while it is closed. The target draws on the CPU, so no
// graphics device is made; the previews are DWM thumbnails, which DWM draws, so they cost
// the process only a handle. The glass is DWM's to draw too: its window and compositor
// go with the opening, and only the dispatcher queue they need stays for the thread.
class Switcher {
public:
    void Start(bool back, bool win);
    void Step(int delta);
    void Commit(int index);
    void Cancel();
    void Close();
    void Stop();
    void CloseSelected() { CloseWindowAt(selected_); }
    bool IsOpen() const { return hwnd_ != nullptr; }
    int Cols() const { return cols_; }

private:
    friend struct SwitcherHost;  // tools/switcher-host.cpp: draws the panel into pictures, with no window

    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    RECT Plan();
    bool Open(Parts& parts);
    bool TakeWaiting();
    int Stepped(int delta) const;
    bool Make();
    bool MakeTarget();
    void Free();
    void FreeTarget();
    com_ptr<ID2D1Bitmap> IconFor(HWND w, float dips);
    void LoadIcons();
    com_ptr<ID2D1Bitmap> FromIcon(HICON icon);
    com_ptr<ID2D1Bitmap> FromBitmap(HBITMAP bitmap);
    void Dress(const BloomLook& from, bool dark);
    RECT Layout(HMONITOR monitor);
    void Count(float workW, float workH);
    RECT Arrange(const RECT& work, float dpi);
    D2D1_SIZE_F CellSize() const;
    void PlaceCells();
    void Relayout();
    void ShowThumbnails();
    void FitThumbnails();
    void SendThumbnails();
    void DropThumbnails();
    void ApplyBackdrop();
    void Paint();
    bool DrawInto(HDC dc, const RECT& rc, auto&& draw);
    HRESULT Draw();
    void DrawPanel();
    void DrawSurface(const D2D1_RECT_F& r, float radius, const bloom::Surface& surface);
    void DrawShadow(const D2D1_RECT_F& r, float radius, const bloom::Cast& cast);
    void DrawName(const Entry& e, ID2D1Bitmap* icon, const D2D1_RECT_F& row, bool centered, uint32_t ink);
    void Replace(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush);
    com_ptr<ID2D1Brush> Fade(const std::vector<bloom::Rim>& colors, float height);
    void ShowShadow();
    int ShadowRoom() const;
    HRESULT DrawPanelShadow(float room);
    void ShowGlass();
    void Stack();
    void DrawIcon(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, float opacity = 1);
    ID2D1PathGeometry* ShapeFor(float width, float height, float radius);
    void FillShape(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush);
    void StrokeShape(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush, float width);
    void DrawPreview(size_t cell);
    int HitTest(POINT pt) const;
    // What a mouse button is on: a window's cell, and there its close button or the rest.
    struct Press {
        HWND window = nullptr;  // none: no cell
        bool onButton = false, right = false;
        bool operator==(const Press&) const = default;
    };
    Press PressAt(POINT pt, bool right) const;
    Press Released(POINT pt, bool right);
    void EndPress();
    void TrackLeave();
    void Hover(POINT pt, bool again = false);
    void HoverAtCursor();
    D2D1_RECT_F ButtonAt(size_t cell) const;
    bool OnButton(int index, POINT pt) const;
    void ShowButton();
    void DrawButton(const D2D1_RECT_F& at, bool hot);
    void CloseWindowAt(int index);
    void DropClosed();

    bool Previews() const { return options_.style == Style::previews; }
    // The first frame, and every frame without a compositor, has a solid panel.
    const bloom::Look& Shown() const { return frosted_ ? seeThrough_ : *look_; }
    const bloom::Surface* SheetRegion() const { return look_->framed ? nullptr : &Shown().region; }
    // A name's type, the icon beside it (previews only) and the height of its row.
    float NameType() const {
        return options_.titles == Titles::selected ? look_->type.row.size : kNameType[options_.size];
    }
    float NameIcon() const { return Previews() ? kNameIcon[options_.size] : 0; }
    float NameHeight() const { return std::max(NameIcon(), std::ceil(NameType() * kNameLine)); }
    uint32_t NameInk(bool chosen) const { return chosen ? Shown().text : Shown().dim; }
    // A cell's own padding again between the cells and the region round them, so that the ring of the chosen one stands
    // clear of the region's edge.
    static constexpr float CellsEdge() { return 2 * kCellPad; }
    float PictureOpacity(int index) const { return index == hover_ || index == selected_ ? 1 : kOtherPictures; }

    HWND hwnd_ = nullptr;
    HMONITOR monitor_ = nullptr;
    Options options_;
    // The opening's look (Dress), and the same with its glass as Bloom's 유리 투명도 has it.
    const bloom::Look* look_ = &bloom::LookFor(bloom::Style::kDefault, true);
    bloom::Look seeThrough_ = *look_;
    uint32_t accent_ = 0, ring_ = 0;  // the input colour, and its visible ink on this look
    bool glass_ = false;
    std::vector<Entry> entries_;
    int selected_ = 0, hover_ = -1;
    Press press_;  // where a mouse button went down, until it comes up or the cells move
    bool switching_ = false;
    HWND before_ = nullptr;

    // The close button on the window under the mouse: a window of its own (ShowButton), lit
    // while the mouse is on it.
    HWND button_ = nullptr;
    bool buttonHot_ = false;
    // What the button is drawn on, made on the first hover and kept for the opening: a
    // memory DC with a square bitmap of buttonSize_ pixels selected into it.
    HDC buttonDc_ = nullptr;
    HBITMAP buttonDib_ = nullptr;
    HGDIOBJ buttonOld_ = nullptr;  // the DC's own bitmap, put back before the DC goes
    int buttonSize_ = 0;
    // Under the panel's window its glass (ShowGlass), and under that the window that holds its
    // shadow (ShowShadow). frosted_: the glass is on the screen, so the panel is drawn
    // see-through over it.
    glass::Glass frost_;
    bool frosted_ = false;
    HWND shadow_ = nullptr;
    // The thread's buffered painting is on for this opening (Open), to be let go by Close.
    bool buffered_ = false;
    // Windows asked to close and not gone yet, and since when.
    std::vector<HWND> closing_;
    ULONGLONG closingSince_ = 0;

    // Layout in DIPs.
    float dpi_ = 96, width_ = 0, height_ = 0;
    float cellRadius_ = 0;                // a cell's corner
    float preview_ = 0;                   // the height of the box a preview fits in
    float rowHeight_ = 0, rowPitch_ = 0;  // a row's height, and from one row to the next
    float regionEnd_ = 0;                 // the bottom of the region that holds the rows, in a look that has regions
    float under_ = 0;                     // where the chosen window's name under the rows begins; 0: none there
    int cols_ = 1, perPage_ = 1;
    struct Cell {
        D2D1_RECT_F at;       // what the mouse takes and the chosen window's surface fills
        D2D1_RECT_F picture;  // the icon, or the box the preview fits in
    };
    std::vector<Cell> cells_;  // the current page's
    int first_ = 0;            // the entry in the first cell
    // Previews: one per cell, null where the window gives no thumbnail.
    struct Thumbnail {
        HTHUMBNAIL id = nullptr;
        SIZE source{};
        RECT dest{};       // in pixels of the switcher's client area,
        BYTE opacity = 0;  // and how strongly it shows (FitThumbnails);
        RECT sentDest{};   // both as DWM was last told (SendThumbnails)
        BYTE sentOpacity = 0;
    };
    std::vector<Thumbnail> thumbnails_;

    com_ptr<ID2D1Factory> d2d_;
    com_ptr<ID2D1DCRenderTarget> target_;
    com_ptr<ID2D1DeviceContext> context_;  // the same target, for its better scaling
    com_ptr<ID2D1StrokeStyle> round_;      // the cross's round ends
    com_ptr<IDWriteFactory> dwrite_;
    com_ptr<IDWriteTextFormat> font_;  // a name's
    com_ptr<IDWriteInlineObject> ellipsis_;
    com_ptr<IWICImagingFactory> wic_;
    // One opening's icons by source, so windows of one program share theirs.
    std::unordered_map<std::wstring, com_ptr<ID2D1Bitmap>> icons_;
    // One opening's windows by what their icons are looked up by (IconFor), and what is left of the
    // time it waits for them to give theirs.
    std::unordered_map<HWND, IconSource> sources_;
    std::chrono::steady_clock::duration iconWait_{};
    // One opening's corner shapes by size, each made at the origin (ShapeFor).
    struct Shape {
        float width, height, radius;
        com_ptr<ID2D1PathGeometry> path;
    };
    std::vector<Shape> shapes_;
    // One opening's soft edges by shadow and corner (DrawShadow): a strip along a side and a quarter round a corner.
    struct Soft {
        bloom::Cast cast;
        float corner;
        com_ptr<ID2D1LinearGradientBrush> strip;
        com_ptr<ID2D1RadialGradientBrush> quarter;
    };
    std::vector<Soft> softs_;
    // A frame's brushes: any one color, and the panel's own fill, to put it back where something was drawn on it.
    com_ptr<ID2D1SolidColorBrush> ink_;
    com_ptr<ID2D1Brush> ground_;
};

// Messages from the hook thread to the switcher's thread, through its message window.
enum : UINT {
    kStart = WM_APP + 1,  // wParam: 1 back (Shift), lParam: 1 Win held
    kStep,                // wParam: steps as int, lParam: 1 by rows, 2 from a Tab without Ctrl
    kCommit,
    kCancel,
    kClose,  // the selected window
    kStopUi,
    kFrosted,  // to the panel's window: its glass is on the screen (Glass::Show)
    kGiveUp,   // to the panel's window: it no longer fits the screen or cannot be drawn
};
enum : UINT_PTR { kAltTimer = 1, kCloseTimer };
// How often a window asked to close is looked for, and how long before one that stays (a
// program asking to save first) is left in the list.
constexpr UINT kCloseCheckMs = 100;
constexpr ULONGLONG kCloseWaitMs = 5000;
constexpr wchar_t kClassName[] = L"AltTabPerMonitor.IconSwitcher";

// Set by the hook thread when it takes a Tab, cleared once the switcher is done.
std::atomic<bool> g_active{false};

LRESULT CALLBACK Switcher::Proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(
                              reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    }
    auto* self = reinterpret_cast<Switcher*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self || !self->hwnd_) return DefWindowProcW(hwnd, msg, wp, lp);
    if (hwnd != self->hwnd_) {
        if (hwnd != self->button_) return DefWindowProcW(hwnd, msg, wp, lp);
        // The layered window normally lets the mouse through. If it receives either half of a click
        // itself, use the panel's coordinates and the same press as the panel, never activate the overlay.
        if (msg == WM_NCHITTEST) return HTTRANSPARENT;
        if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        if (msg != WM_MOUSEMOVE && msg != WM_LBUTTONDOWN && msg != WM_LBUTTONUP && msg != WM_RBUTTONDOWN &&
            msg != WM_RBUTTONUP) {
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        MapWindowPoints(hwnd, self->hwnd_, &pt, 1);
        lp = MAKELPARAM(pt.x, pt.y);
    }
    try {
        return self->Handle(msg, wp, lp);
    } catch (...) {
        self->Close();
        Wh_Log(L"switcher window message %u failed", msg);
        return 0;
    }
}

LRESULT Switcher::Handle(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT:
            Paint();
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wp == kAltTimer && GetAsyncKeyState(VK_MENU) >= 0) {
                // The hook missed Alt going up (an elevated window took the keys).
                Commit(-1);
            } else if (wp == kCloseTimer) {
                DropClosed();
            }
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && !switching_) Close();
            return 0;
        case kFrosted:
            if (frost_.Window() && !frosted_) {
                frosted_ = true;
                if (button_) ShowButton();
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return 0;
        case WM_MOUSEMOVE:
            Hover({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
            return 0;
        case WM_MOUSELEAVE:
            // A leave can be queued as the button moves over the panel. While captured, the actual
            // movement or release tells us whether the pointer went off the cross.
            if (press_.onButton && hwnd_ && GetCapture() == hwnd_) return 0;
            EndPress();
            Hover({-1, -1});
            return 0;
        case WM_CAPTURECHANGED:
            press_ = {};
            TrackLeave();  // a leave ignored during capture used up the previous request
            return 0;
        case WM_CANCELMODE:
            EndPress();
            return 0;
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            EndPress();
            press_ = PressAt({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, msg == WM_RBUTTONDOWN);
            if (press_.onButton && hwnd_) SetCapture(hwnd_);
            return 0;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP: {  // the right button closes the window clicked, with no menu
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            Press click = Released(pt, msg == WM_RBUTTONUP);
            if (!click.window) return 0;
            // Giving up capture can dispatch messages before the click takes effect.
            const int index = HitTest(pt);
            if (index < 0 || entries_[index].hwnd != click.window) return 0;
            if (click.right || click.onButton) {
                CloseWindowAt(index);
            } else {
                Commit(index);
            }
            return 0;
        }
        case WM_SYSCOMMAND:
            if ((wp & 0xFFF0) == SC_KEYMENU) return 0;  // Alt going up
            break;
        // The panel, its pictures, glass and shadow are all laid out for the screen as it was at the opening, so with
        // another scale, resolution or set of monitors the switcher closes, and the next opening fits. Not from in
        // here: Windows may send these while the panel is still being opened or drawn.
        case WM_DPICHANGED: {
            float x = 0, y = 0;  // Windows may also tell a new window of the scale it was laid out for
            if (target_) target_->GetDpi(&x, &y);
            if (LOWORD(wp) != std::lround(x)) PostMessageW(hwnd_, kGiveUp, 0, 0);
            return 0;
        }
        case WM_DISPLAYCHANGE:
            PostMessageW(hwnd_, kGiveUp, 0, 0);
            return 0;
        case kGiveUp:
            // As Escape closes it, but not back to a window that was minimized meanwhile: its monitor is gone, or it is
            // a game that gave the screen's resolution back and would take it again.
            if (IsIconic(before_)) before_ = nullptr;
            Cancel();
            return 0;
        case WM_WINDOWPOSCHANGED:
            // What lies under the panel stays there when the panel comes to the front.
            if (!(reinterpret_cast<const WINDOWPOS*>(lp)->flags & SWP_NOZORDER)) Stack();
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

bool Switcher::Make() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.put())) || !MakeTarget()) return false;
    d2d_->CreateStrokeStyle(
        D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND), nullptr, 0,
        round_.put());
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(dwrite_.put())))) {
        return false;
    }
    if (FAILED(dwrite_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                                         DWRITE_FONT_STRETCH_NORMAL, NameType(), L"", font_.put())) ||
        FAILED(dwrite_->CreateEllipsisTrimmingSign(font_.get(), ellipsis_.put()))) {
        return false;
    }
    font_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    font_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    font_->SetTrimming(&trimming, ellipsis_.get());
    return SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(wic_.put())));
}

// The target, in place of the one before if there was one.
bool Switcher::MakeTarget() {
    FreeTarget();
    auto props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_);
    if (FAILED(d2d_->CreateDCRenderTarget(&props, target_.put()))) return false;
    context_ = target_.try_as<ID2D1DeviceContext>();
    return true;
}

// The target and all that was made on it, which draws on no other.
void Switcher::FreeTarget() {
    for (auto& e : entries_) e.icon = e.big = nullptr;
    icons_.clear();
    std::vector<Soft>().swap(softs_);
    ink_ = nullptr;
    ground_ = nullptr;
    context_ = nullptr;
    target_ = nullptr;
}

void Switcher::Free() {
    DropThumbnails();
    FreeTarget();
    sources_.clear();
    std::vector<Shape>().swap(shapes_);
    round_ = nullptr;
    d2d_ = nullptr;
    ellipsis_ = nullptr;
    font_ = nullptr;
    dwrite_ = nullptr;
    wic_ = nullptr;
    // The close button's bitmap, after the target that drew on it.
    if (buttonDc_) {
        if (buttonDib_) {
            SelectObject(buttonDc_, buttonOld_);
            DeleteObject(buttonDib_);
        }
        DeleteDC(buttonDc_);
    }
    buttonDc_ = nullptr;
    buttonDib_ = nullptr;
    buttonOld_ = nullptr;
    buttonSize_ = 0;
}

// Both check that the panel is still there: a shell call before them (IconFor) may have
// let a message close it, which frees the factories.
com_ptr<ID2D1Bitmap> Switcher::FromIcon(HICON icon) {
    com_ptr<IWICBitmap> source;
    com_ptr<IWICFormatConverter> converter;
    com_ptr<ID2D1Bitmap> bitmap;
    if (icon && wic_ && target_ && SUCCEEDED(wic_->CreateBitmapFromHICON(icon, source.put())) &&
        SUCCEEDED(wic_->CreateFormatConverter(converter.put())) &&
        SUCCEEDED(converter->Initialize(source.get(), GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeCustom))) {
        target_->CreateBitmapFromWicBitmap(converter.get(), nullptr, bitmap.put());
    }
    return bitmap;
}

com_ptr<ID2D1Bitmap> Switcher::FromBitmap(HBITMAP hbitmap) {
    com_ptr<IWICBitmap> source;
    com_ptr<IWICFormatConverter> converter;
    com_ptr<ID2D1Bitmap> bitmap;
    if (wic_ && target_ &&
        SUCCEEDED(wic_->CreateBitmapFromHBITMAP(hbitmap, nullptr, WICBitmapUsePremultipliedAlpha,
                                                source.put())) &&
        SUCCEEDED(wic_->CreateFormatConverter(converter.put())) &&
        SUCCEEDED(converter->Initialize(source.get(), GUID_WICPixelFormat32bppPBGRA,
                                        WICBitmapDitherTypeNone, nullptr, 0,
                                        WICBitmapPaletteTypeCustom))) {
        target_->CreateBitmapFromWicBitmap(converter.get(), nullptr, bitmap.put());
    }
    return bitmap;
}

// "path,index" as the shell writes an icon location, at px pixels.
HICON LoadIconLocation(const std::wstring& location, int px) {
    std::wstring path = location;
    int index = PathParseIconLocationW(path.data());
    path.resize(wcslen(path.c_str()));
    HICON icon = nullptr;
    if (SHDefExtractIconW(path.c_str(), index, 0, &icon, nullptr, MAKELONG(px, px)) != S_OK) {
        return nullptr;
    }
    return icon;
}

com_ptr<ID2D1Bitmap> Switcher::IconFor(HWND w, float dips) {
    int px = static_cast<int>(std::lround(dips * dpi_ / 96));
    auto shared = [&](std::wstring key, auto&& make) -> com_ptr<ID2D1Bitmap> {
        key += L'@' + std::to_wstring(px);
        if (auto it = icons_.find(key); it != icons_.end()) return it->second;
        com_ptr<ID2D1Bitmap> bitmap = make();
        if (bitmap) icons_.emplace(std::move(key), bitmap);
        return bitmap;
    };
    auto fromLocation = [&](const std::wstring& location) {
        return shared(L"icon:" + location, [&] {
            com_ptr<ID2D1Bitmap> bitmap;
            if (HICON icon = LoadIconLocation(location, px)) {
                bitmap = FromIcon(icon);
                DestroyIcon(icon);
            }
            return bitmap;
        });
    };

    // What an earlier size's lookup read of this window. The copy is what is worked on
    // and put back: a shell call below may let a message close the panel, which empties
    // sources_, and nothing read after that belongs to the next opening.
    HWND panel = hwnd_;
    IconSource source;
    if (auto it = sources_.find(w); it != sources_.end()) source = it->second;
    auto keep = [&] {
        if (hwnd_ && hwnd_ == panel) sources_[w] = source;
    };

    // An icon the window names for the taskbar (web apps, apps that host others). Both of
    // the shell's keys come from one opening of the window's store.
    if (!source.keys) {
        com_ptr<IPropertyStore> store;
        if (SUCCEEDED(SHGetPropertyStoreForWindow(w, IID_PPV_ARGS(store.put())))) {
            source.relaunch = StoreString(store.get(), kRelaunchIconResource);
            source.aumid = StoreString(store.get(), kAppUserModelId);
        }
        source.keys = true;
        keep();
    }
    if (!source.relaunch.empty()) {
        if (auto bitmap = fromLocation(source.relaunch)) return bitmap;
    }
    // A packaged app: its logo from the Apps folder. A framed app's id comes from its
    // frame, before the one the window's store gave.
    if (!source.app) {
        wchar_t name[64];
        if (GetClassNameW(w, name, ARRAYSIZE(name)) && Is(name, L"ApplicationFrameWindow")) {
            if (auto framed = FramedAppId(w); !framed.empty()) source.aumid = std::move(framed);
        }
        source.app = true;
        keep();
    }
    const std::wstring& aumid = source.aumid;
    if (!aumid.empty() && aumid.find(L'!') != std::wstring::npos) {
        auto bitmap = shared(L"app:" + aumid, [&] {
            com_ptr<ID2D1Bitmap> result;
            com_ptr<IShellItemImageFactory> factory;
            HBITMAP hbitmap = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName((L"shell:AppsFolder\\" + aumid).c_str(),
                                                      nullptr,
                                                      IID_PPV_ARGS(factory.put()))) &&
                SUCCEEDED(factory->GetImage({px, px}, SIIGBF_ICONONLY, &hbitmap))) {
                result = FromBitmap(hbitmap);
                DeleteObject(hbitmap);
            }
            return result;
        });
        if (bitmap) return bitmap;
    }
    // The window's own icon when it is big enough, else its program's at the right size.
    HICON own = WindowIcon(w, iconWait_);
    if (!source.program) {
        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        source.exe = ProcessPath(pid);
        source.program = true;
        keep();
    }
    const std::wstring& exe = source.exe;
    if (!exe.empty() && !IsHostProcess(exe) && (!own || IconWidth(own) < px)) {
        if (auto bitmap = fromLocation(exe + L",0")) return bitmap;
    }
    if (own) return FromIcon(own);
    return shared(L"default", [&] { return FromIcon(LoadIconW(nullptr, IDI_APPLICATION)); });
}

// Takes the look of one opening.
void Switcher::Dress(const BloomLook& from, bool dark) {
    const auto& look = bloom::LookFor(from.style, dark);
    uint32_t accent = dark ? from.accent.dark : from.accent.light;
    if (&look != look_ || accent_ != accent) {
        accent_ = accent;
        ring_ = bloom::TonesFor(look, accent).accent;
    }
    look_ = &look;
    seeThrough_ = bloom::GlassAt(look, from.see, from.cards);
    // On the framed look the switcher skips the region: even a hovered name lies over the bare panel.
    if (look.framed) {
        seeThrough_.dim = bloom::Readable(seeThrough_.dim, seeThrough_, bloom::Flat(look.plane1), bloom::kWordContrast,
                                          bloom::On::kPanel);
    }
}

D2D1_SIZE_F Switcher::CellSize() const {
    const bool named = options_.titles == Titles::all;
    if (!Previews()) {
        float side = kIconSizes[options_.size] + 2 * kIconPad;
        if (!named) return {side, side};
        return {std::max(side, std::round(kIconNameWidth * NameType())), side + kIconNameGap + NameHeight()};
    }
    return {std::round(preview_ * kPreviewShape) + 2 * kCellPad,
            kCellPad + preview_ + (named ? kNameGap + NameHeight() + kNameEnd : kCellPad)};
}

// Sizes the panel for the entries on the monitor and centers it in the work area.
RECT Switcher::Layout(HMONITOR monitor) {
    UINT dx = 96, dy = 96;
    GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dx, &dy);
    MONITORINFO info{sizeof(info)};
    GetMonitorInfoW(monitor, &info);
    return Arrange(info.rcWork, static_cast<float>(dx));
}

// How many windows a row and a page hold, and how large their pictures are, on a work area in DIPs. A single preview
// too large for the monitor (a small one at a high scale): all are as small as lets it into the panel's room.
void Switcher::Count(float workW, float workH) {
    const float maxW = workW * kRoomWide - 2 * kCountEdge;
    const float bottom = options_.titles == Titles::selected ? NameHeight() + kCountUnder : kCountEdge;
    const float maxH = workH * kRoomHigh - kCountEdge - bottom;
    const float more = Previews() && options_.titles == Titles::all ? kCountName : 0;
    preview_ = kPreviewHeights[options_.size];
    D2D1_SIZE_F cell = CellSize();
    if (Previews() && (2 * kCountEdge + cell.width > workW || kCountEdge + cell.height + more + bottom > workH)) {
        const float box = std::min(maxH - more - (cell.height - preview_), (maxW - 2 * kCellPad) / kPreviewShape);
        preview_ = std::max(std::floor(box), kFallbackIcon);
        cell = CellSize();
    }
    cell.height += more;
    const int n = static_cast<int>(entries_.size());
    cols_ = std::clamp(static_cast<int>((maxW + kCellGap) / (cell.width + kCellGap)), 1, n);
    const int rows = std::max(1, static_cast<int>((maxH - cell.height) / (cell.height + kCellGap)) + 1);
    perPage_ = cols_ * std::min((n + cols_ - 1) / cols_, rows);
}

// The same for a work area in pixels.
RECT Switcher::Arrange(const RECT& work, float dpi) {
    dpi_ = dpi;
    float scale = dpi_ / 96;
    float workW = (work.right - work.left) / scale, workH = (work.bottom - work.top) / scale;
    Count(workW, workH);
    const int rows = perPage_ / cols_;
    const float edge = CellsEdge();
    cellRadius_ = look_->corner.row;
    // Below the rows: what is left of their region where they lie on one, then the chosen window's name on the bare
    // panel.
    const bool named = options_.titles == Titles::selected;
    const float inside = SheetRegion() ? edge - look_->size.regionGap : 0;
    const float over = SheetRegion() ? inside + kUnderGap : kUnderCells;
    const float bottom = named ? over + NameHeight() + kUnderEnd : edge;
    // On a small monitor the look's own margins may not fit round the page as it was counted: the pictures of a single
    // row give way, then the last column.
    if (const D2D1_SIZE_F one = CellSize(); Previews()) {
        float box = std::min(workH - edge - bottom - (one.height - preview_),
                             (workW - 2 * edge - 2 * kCellPad) / kPreviewShape);
        preview_ = std::min(preview_, std::max(std::floor(box), kFallbackIcon));
    }
    const D2D1_SIZE_F cell = CellSize();
    if (2 * edge + cols_ * cell.width + (cols_ - 1) * kCellGap > workW && cols_ > 1) {
        cols_ = std::max(static_cast<int>((workW - 2 * edge + kCellGap) / (cell.width + kCellGap)), 1);
        perPage_ = cols_ * rows;
    }
    rowHeight_ = cell.height;
    rowPitch_ = rowHeight_ + kCellGap;

    width_ = 2 * edge + cols_ * cell.width + (cols_ - 1) * kCellGap;
    if (named) width_ = std::max(width_, std::min(kUnderRoom, workW * kRoomWide));
    height_ = edge + rowHeight_ + (rows - 1) * rowPitch_ + bottom;
    regionEnd_ = height_ - bottom + inside;
    under_ = named ? height_ - kUnderEnd - NameHeight() : 0;
    int w = static_cast<int>(std::lround(width_ * scale));
    int h = static_cast<int>(std::lround(height_ * scale));
    int x = work.left + (work.right - work.left - w) / 2;
    int y = work.top + (work.bottom - work.top - h) / 2;
    return {x, y, x + w, y + h};
}

// Puts the selected entry's page in the cells, each row in the middle of the panel, on whole
// pixels.
void Switcher::PlaceCells() {
    const float scale = dpi_ / 96;
    auto whole = [&](float v) { return std::round(v * scale) / scale; };
    const D2D1_SIZE_F size = CellSize();
    int count = static_cast<int>(entries_.size());
    first_ = selected_ / perPage_ * perPage_;
    int shown = std::min(perPage_, count - first_);
    EndPress();
    cells_.clear();
    float x = 0;
    for (int i = 0; i < shown; i++) {
        int row = i / cols_, col = i % cols_;
        if (!col) {
            int inRow = std::min(cols_, shown - i);
            x = whole((width_ - inRow * size.width - (inRow - 1) * kCellGap) / 2);
        }
        float y = whole(CellsEdge() + row * rowPitch_);
        Cell cell{D2D1::RectF(x, y, x + size.width, y + size.height), {}};
        if (Previews()) {
            cell.picture = {x + kCellPad, y + kCellPad, x + size.width - kCellPad, y + kCellPad + preview_};
        } else {
            float icon = kIconSizes[options_.size], left = whole(x + (size.width - icon) / 2);
            cell.picture = {left, y + kIconPad, left + icon, y + kIconPad + icon};
        }
        cells_.push_back(cell);
        x += size.width + kCellGap;
    }
}

// The panel again for the windows left after some closed, on the same monitor.
void Switcher::Relayout() {
    RECT r = Layout(monitor_);
    PlaceCells();
    SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    ShowGlass();
    ShowShadow();
    ShowThumbnails();
    HoverAtCursor();
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// Previews: asks DWM to draw each cell's window. DWM draws them over the switcher's own
// pixels.
void Switcher::ShowThumbnails() {
    DropThumbnails();
    if (!Previews() || !hwnd_) return;
    thumbnails_.resize(cells_.size());
    for (size_t i = 0; i < cells_.size(); i++) {
        Thumbnail& t = thumbnails_[i];
        if (FAILED(DwmRegisterThumbnail(hwnd_, entries_[first_ + i].hwnd, &t.id))) {
            t.id = nullptr;
            continue;
        }
        // A minimized window may give only its caption's sliver; it gets its icon instead.
        if (FAILED(DwmQueryThumbnailSourceSize(t.id, &t.source)) || t.source.cx < 48 || t.source.cy < 48) {
            DwmUnregisterThumbnail(t.id);
            t.id = nullptr;
        }
    }
    FitThumbnails();
    SendThumbnails();
}

// Works out where each window's picture goes in its box, fitted and never enlarged, and how
// strongly it shows.
void Switcher::FitThumbnails() {
    float scale = dpi_ / 96;
    for (size_t i = 0; i < std::min(thumbnails_.size(), cells_.size()); i++) {
        Thumbnail& t = thumbnails_[i];
        if (!t.id) continue;
        const D2D1_RECT_F& box = cells_[i].picture;
        float bw = (box.right - box.left) * scale, bh = (box.bottom - box.top) * scale;
        float fit = std::min({bw / t.source.cx, bh / t.source.cy, 1.f});
        int w = static_cast<int>(std::lround(t.source.cx * fit));
        int h = static_cast<int>(std::lround(t.source.cy * fit));
        int x = static_cast<int>(std::lround(box.left * scale + (bw - w) / 2));
        int y = static_cast<int>(std::lround(box.top * scale + (bh - h) / 2));
        t.dest = {x, y, x + w, y + h};
        t.opacity = static_cast<BYTE>(std::lround(255 * PictureOpacity(first_ + static_cast<int>(i))));
    }
}

// Tells DWM which pictures moved or show otherwise than before. Right after a paint, so that
// they change on the screen with the panel under them. One that DWM refuses is let go, and the
// next paint puts the window's icon there.
void Switcher::SendThumbnails() {
    bool flushed = false, refused = false;
    for (Thumbnail& t : thumbnails_) {
        if (!t.id || (t.opacity == t.sentOpacity && EqualRect(&t.dest, &t.sentDest))) continue;
        if (!std::exchange(flushed, true)) GdiFlush();
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_VISIBLE | DWM_TNP_OPACITY |
                    DWM_TNP_SOURCECLIENTAREAONLY;
        p.rcDestination = t.dest;
        p.opacity = t.opacity;
        p.fVisible = TRUE;
        p.fSourceClientAreaOnly = FALSE;
        if (SUCCEEDED(DwmUpdateThumbnailProperties(t.id, &p))) {
            t.sentDest = t.dest;
            t.sentOpacity = t.opacity;
        } else {
            DwmUnregisterThumbnail(t.id);
            t.id = nullptr;
            refused = true;
        }
    }
    if (refused) InvalidateRect(hwnd_, nullptr, FALSE);
}

void Switcher::DropThumbnails() {
    for (auto& t : thumbnails_) {
        if (t.id) DwmUnregisterThumbnail(t.id);
    }
    std::vector<Thumbnail>().swap(thumbnails_);
}

// A see-through window: no backdrop, corners or border of DWM's, the frame spread over the
// whole window so that its pixels' alpha counts. The panel is drawn on it (Draw), so its
// corners can be Bloom's G2 curve, which DWM's rounding and acrylic cannot follow.
void Switcher::ApplyBackdrop() {
    BOOL noAnimation = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_TRANSITIONS_FORCEDISABLED, &noAnimation,
                          sizeof(noAnimation));
    DWM_WINDOW_CORNER_PREFERENCE square = DWMWCP_DONOTROUND;
    DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &square, sizeof(square));
    COLORREF none = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(hwnd_, DWMWA_BORDER_COLOR, &none, sizeof(none));
    DWM_SYSTEMBACKDROP_TYPE backdrop = DWMSBT_NONE;
    DwmSetWindowAttribute(hwnd_, DWMWA_SYSTEMBACKDROP_TYPE, &backdrop, sizeof(backdrop));
    MARGINS all{-1, -1, -1, -1};
    DwmExtendFrameIntoClientArea(hwnd_, &all);
    // Glass, where Windows' transparency effects are on too.
    glass_ = options_.glass && PersonalizeValue(L"EnableTransparency", 1) != 0;
}

// The icons the page shown draws, loaded before any drawing starts. The shell calls in
// IconFor can run a modal loop that hands this thread's window messages on (a timer, a
// click), which may close the panel or lay it out again; each entry is looked up afresh
// after its call, and the loading stops once the panel is gone.
void Switcher::LoadIcons() {
    auto load = [&](size_t index, com_ptr<ID2D1Bitmap> Entry::*slot, float dips) {
        if (!hwnd_ || index >= entries_.size() || entries_[index].*slot) return;
        HWND w = entries_[index].hwnd;
        com_ptr<ID2D1Bitmap> bitmap = IconFor(w, dips);
        if (hwnd_ && index < entries_.size() && entries_[index].hwnd == w) {
            entries_[index].*slot = std::move(bitmap);
        }
    };
    for (size_t i = 0; hwnd_ && i < cells_.size(); i++) {
        size_t index = first_ + i;
        if (!Previews()) {
            load(index, &Entry::icon, kIconSizes[options_.size]);
            continue;
        }
        // As DrawPreview and Draw show them.
        if (i >= thumbnails_.size() || !thumbnails_[i].id) {
            load(index, &Entry::big, kFallbackIcon);
        }
        if (options_.titles == Titles::all ||
            (options_.titles == Titles::selected && static_cast<int>(index) == selected_)) {
            load(index, &Entry::icon, NameIcon());
        }
    }
}

// Has `draw` draw on dc; it ends with the target's EndDraw and returns what that said. A target that Windows took back
// is made anew for one more try, and the panel painted again for its icons, which went with it (LoadIcons). False when
// that fails too.
bool Switcher::DrawInto(HDC dc, const RECT& rc, auto&& draw) try {
    for (bool again : {false, true}) {
        if (again) {
            if (!MakeTarget()) return false;
            InvalidateRect(hwnd_, nullptr, FALSE);
        }
        if (SUCCEEDED(target_->BindDC(dc, &rc)) && draw() != D2DERR_RECREATE_TARGET) return true;
    }
    return false;
} catch (...) {
    return false;
}

// Draws through a buffered paint, which keeps the alpha the see-through window needs.
void Switcher::Paint() {
    // Draw only reads the icons loaded here. A layout change while they load asks for its
    // own paint, but this one draws the new page too, so its icons are loaded until the
    // page and the choice stay put; once the panel has closed there is nothing left to draw.
    HWND hwnd = hwnd_;
    for (;;) {
        const Entry* entries = entries_.data();
        size_t count = entries_.size(), cells = cells_.size();
        int first = first_, selected = selected_;
        LoadIcons();
        if (hwnd_ != hwnd || !target_) return;
        if (entries_.data() == entries && entries_.size() == count && cells_.size() == cells && first_ == first &&
            selected_ == selected) {
            break;
        }
    }
    FitThumbnails();
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd_, &ps);
    RECT rc;
    GetClientRect(hwnd_, &rc);
    BP_PAINTPARAMS params{sizeof(params), BPPF_ERASE, nullptr, nullptr};
    HDC buffer = nullptr;
    bool drawn = true;
    if (HPAINTBUFFER paint = BeginBufferedPaint(hdc, &rc, BPBF_TOPDOWNDIB, &params, &buffer)) {
        drawn = DrawInto(buffer, rc, [&] { return Draw(); });
        EndBufferedPaint(paint, drawn);
    }
    EndPaint(hwnd_, &ps);
    if (!drawn) {
        Cancel();  // a panel that shows nothing takes no presses
        return;
    }
    SendThumbnails();
}

void Switcher::DrawIcon(ID2D1Bitmap* bitmap, D2D1_RECT_F dest, float opacity) {
    if (!bitmap) return;
    if (context_) {
        context_->DrawBitmap(bitmap, &dest, opacity, D2D1_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC, nullptr, nullptr);
    } else {
        target_->DrawBitmap(bitmap, &dest, opacity, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, nullptr);
    }
}

// The corner shape (Squircle) of a size, made once in an opening: every frame draws the
// panel, the chosen cell and each plate, and every frame after the first draws the same few
// sizes again. Null when it cannot be made.
ID2D1PathGeometry* Switcher::ShapeFor(float width, float height, float radius) {
    for (const Shape& s : shapes_) {
        if (s.width == width && s.height == height && s.radius == radius) return s.path.get();
    }
    com_ptr<ID2D1PathGeometry> path = Squircle(d2d_.get(), {0, 0, width, height}, radius);
    if (!path) return nullptr;
    shapes_.push_back({width, height, radius, path});
    return path.get();  // held by shapes_ until the opening ends
}

// The shape is at the origin, so it is drawn through a move to where r is. No radius: a plain
// rectangle.
void Switcher::FillShape(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush) {
    D2D1_RECT_F at{0, 0, r.right - r.left, r.bottom - r.top};
    ID2D1PathGeometry* shape = radius > 0 ? ShapeFor(at.right, at.bottom, radius) : nullptr;
    if (radius > 0 && !shape) return;
    target_->SetTransform(D2D1::Matrix3x2F::Translation(r.left, r.top));
    if (shape) {
        target_->FillGeometry(shape, brush);
    } else {
        target_->FillRectangle(at, brush);
    }
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
}

void Switcher::StrokeShape(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush, float width) {
    ID2D1PathGeometry* shape = ShapeFor(r.right - r.left, r.bottom - r.top, radius);
    if (!shape) return;
    target_->SetTransform(D2D1::Matrix3x2F::Translation(r.left, r.top));
    target_->DrawGeometry(shape, brush, width);
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
}

// A window's name on one line in `row`, after its icon where it has one: from the row's left
// end, or with the two in its middle.
void Switcher::DrawName(const Entry& e, ID2D1Bitmap* icon, const D2D1_RECT_F& row, bool centered, uint32_t ink) {
    float size = icon ? NameIcon() : 0, before = icon ? size + look_->size.iconGap : 0;
    float room = std::max(row.right - row.left - before, 0.f), height = row.bottom - row.top;
    com_ptr<IDWriteTextLayout> text;
    if (FAILED(dwrite_->CreateTextLayout(e.title.c_str(), static_cast<UINT32>(e.title.size()), font_.get(), room,
                                         height, text.put()))) {
        return;
    }
    float left = row.left;
    if (centered) {
        DWRITE_TEXT_METRICS shown{};
        text->GetMetrics(&shown);
        left += std::max((room - shown.width) / 2, 0.f);
    }
    float top = row.top + (height - size) / 2;
    DrawIcon(icon, {left, top, left + size, top + size});
    // The letters' middle on the icon's, whichever font they fell back to.
    DWRITE_LINE_METRICS line{};
    UINT32 lines = 0;
    text->GetLineMetrics(&line, 1, &lines);
    const float down = line.height > 0 ? line.height / 2 - line.baseline + NameType() * kInkMiddle : 0;
    ink_->SetColor(Color(ink));
    target_->DrawTextLayout({left + before, row.top + down}, text.get(), ink_.get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

// What a preview's cell has besides its surface: a line round the thumbnail that DWM puts there, or a
// plate with the app's icon where the window gives none, and with every name shown the name.
void Switcher::DrawPreview(size_t i) {
    const int index = first_ + static_cast<int>(i);
    const bool chosen = index == selected_;
    const D2D1_RECT_F& box = cells_[i].picture;
    const Entry& e = entries_[index];
    if (i < thumbnails_.size() && thumbnails_[i].id) {
        // A window is often of the panel's own tone, white on light or dark on dark: a line round the picture, in whole
        // pixels, shows its end.
        const float scale = 96 / dpi_, line = std::round(dpi_ / 96) * scale;
        const RECT& at = thumbnails_[i].dest;
        const D2D1_RECT_F picture{at.left * scale, at.top * scale, at.right * scale, at.bottom * scale};
        ink_->SetColor(Color(look_->line));
        target_->DrawRectangle(Grown(picture, line / 2), ink_.get(), line);
    } else {
        ink_->SetColor(Color(look_->plane2));
        FillShape(box, cellRadius_, ink_.get());
        ink_->SetColor(Color(look_->line));
        StrokeShape(Grown(box, -0.5f), cellRadius_ - 0.5f, ink_.get(), 1.f);
        float x = (box.left + box.right - kFallbackIcon) / 2;
        float y = (box.top + box.bottom - kFallbackIcon) / 2;
        DrawIcon(e.big.get(), {x, y, x + kFallbackIcon, y + kFallbackIcon}, PictureOpacity(index));
    }
    if (options_.titles != Titles::all) return;
    float top = box.bottom + kNameGap;
    DrawName(e, e.icon.get(), {box.left + kNameInset, top, box.right - kNameInset, top + NameHeight()}, false,
             NameInk(chosen));
}

// A brush whose colors run down from y = 0 to `height`; a plain one where they are all the same, as that fills
// faster. Null when it cannot be made.
com_ptr<ID2D1Brush> Switcher::Fade(const std::vector<bloom::Rim>& colors, float height) {
    com_ptr<ID2D1Brush> brush;
    if (std::ranges::all_of(colors, [&](const bloom::Rim& c) { return c.colour == colors[0].colour; })) {
        com_ptr<ID2D1SolidColorBrush> plain;
        target_->CreateSolidColorBrush(Color(colors[0].colour), plain.put());
        brush = plain;
        return brush;
    }
    std::vector<D2D1_GRADIENT_STOP> stops;
    for (const bloom::Rim& c : colors) stops.push_back({c.at, Color(c.colour)});
    com_ptr<ID2D1GradientStopCollection> made;
    com_ptr<ID2D1LinearGradientBrush> fade;
    if (SUCCEEDED(target_->CreateGradientStopCollection(stops.data(), static_cast<UINT32>(stops.size()), made.put()))) {
        target_->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0, 0}, {0, height}), made.get(),
                                           fade.put());
    }
    brush = fade;
    return brush;
}

// How much of a shadow is left `out` from the edge of the shape that casts it (negative:
// inside), as a blur of the deviation `sigma` leaves it.
float Left(float out, float sigma) {
    return 0.5f * std::erfc(out / (sigma * 1.4142135f));
}

// A soft shadow of the rounded rectangle r, close to what a blur would leave. The shadow's
// own shape is r grown by the spread and moved down; that shape drawn in, its core, is under
// r wherever the shadow falls and is left out. Round the core go a strip along each side and a
// quarter circle at each corner, each a gradient as dark as a blurred edge is that far out. A
// blur also rounds a corner off, so the shape's own is taken as round as fits a true blur best
// (within 3 % of the shadow's strength). They also lie on the rim of r, which the caller
// clears (Replace).
void Switcher::DrawShadow(const D2D1_RECT_F& r, float radius, const bloom::Cast& cast) {
    constexpr int kSteps = 16;
    constexpr float kRounded = 1.8f;  // of the blur's deviation
    if (!(cast.colour >> 24) || cast.blur <= 0) return;
    float in = std::max(cast.down + cast.spread, 0.f), reach = in + cast.blur, sigma = cast.blur / 2;
    D2D1_RECT_F shape = Grown({r.left, r.top + cast.down, r.right, r.bottom + cast.down}, cast.spread);
    float half = std::min(shape.right - shape.left, shape.bottom - shape.top) / 2;
    if (half <= in) return;
    float corner =
        std::max(std::min(std::hypot(std::max(radius + cast.spread, 0.f), kRounded * sigma), half) - in, 0.f);
    float span = corner + reach;
    D2D1_RECT_F core = Grown(shape, -in);
    // The core without its corners: the strips run along it.
    D2D1_RECT_F mid = Grown(core, -corner);

    // The two gradients are made once in an opening: every frame draws the same ones.
    auto same = [&](const Soft& s) {
        return s.corner == corner && s.cast.down == cast.down && s.cast.blur == cast.blur &&
               s.cast.spread == cast.spread && s.cast.colour == cast.colour;
    };
    auto soft = std::find_if(softs_.begin(), softs_.end(), same);
    if (soft == softs_.end()) {
        // By the distance from the core, along a strip and from a corner's center; the first
        // stop of the latter covers the core's own corner.
        D2D1_GRADIENT_STOP along[kSteps + 1], round[kSteps + 2];
        for (int i = 0; i <= kSteps; i++) {
            float out = reach * i / kSteps;
            D2D1_COLOR_F color = Color(cast.colour);
            color.a *= i == kSteps ? 0 : Left(out - in, sigma);
            along[i] = {out / reach, color};
            round[i + 1] = {(corner + out) / span, color};
        }
        round[0] = {0, round[1].color};
        com_ptr<ID2D1GradientStopCollection> alongStops, roundStops;
        Soft made{cast, corner, nullptr, nullptr};
        if (FAILED(target_->CreateGradientStopCollection(along, ARRAYSIZE(along), alongStops.put())) ||
            FAILED(target_->CreateGradientStopCollection(round, ARRAYSIZE(round), roundStops.put())) ||
            FAILED(target_->CreateLinearGradientBrush({}, alongStops.get(), made.strip.put())) ||
            FAILED(target_->CreateRadialGradientBrush({{}, {}, span, span}, roundStops.get(), made.quarter.put()))) {
            return;
        }
        softs_.push_back(std::move(made));
        soft = softs_.end() - 1;
    }
    ID2D1LinearGradientBrush* strip = soft->strip.get();
    ID2D1RadialGradientBrush* quarter = soft->quarter.get();
    // Whole pixels, so that the pieces meet without a seam.
    target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);
    auto fill = [&](const D2D1_RECT_F& piece, ID2D1Brush* brush) {
        if (piece.right > piece.left && piece.bottom > piece.top) target_->FillRectangle(piece, brush);
    };
    auto side = [&](D2D1_POINT_2F from, D2D1_POINT_2F to, const D2D1_RECT_F& piece) {
        strip->SetStartPoint(from);
        strip->SetEndPoint(to);
        fill(piece, strip);
    };
    side({0, core.top}, {0, core.top - reach}, {mid.left, core.top - reach, mid.right, core.top});
    side({0, core.bottom}, {0, core.bottom + reach},
         {mid.left, core.bottom, mid.right, core.bottom + reach});
    side({core.left, 0}, {core.left - reach, 0},
         {core.left - reach, mid.top, core.left, mid.bottom});
    side({core.right, 0}, {core.right + reach, 0},
         {core.right, mid.top, core.right + reach, mid.bottom});
    for (int i = 0; i < 4; i++) {
        bool right = i & 1, bottom = i & 2;
        D2D1_POINT_2F center{right ? mid.right : mid.left, bottom ? mid.bottom : mid.top};
        quarter->SetCenter(center);
        float x = right ? center.x : center.x - span, y = bottom ? center.y : center.y - span;
        fill({x, y, x + span, y + span}, quarter);
    }
    target_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
}

// Puts a brush's color where the shape is in place of what is drawn there, see-through or not.
// Only with a device context, which a caller that needs this checks for. The panel's own fill
// (ground_) lands where it was.
void Switcher::Replace(const D2D1_RECT_F& r, float radius, ID2D1Brush* brush) {
    if (!brush) return;
    brush->SetTransform(D2D1::Matrix3x2F::Translation(-r.left, -r.top));
    context_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
    FillShape(r, radius, brush);
    context_->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
    brush->SetTransform(D2D1::Matrix3x2F::Identity());
}

// The panel: its fill, see-through over its glass and solid without one, the line just inside its edge, and the region
// its rows lie on, unless the look has them on the bare panel. Its shadows are on a window under this one (ShowShadow).
void Switcher::DrawPanel() {
    D2D1_RECT_F panel{0, 0, width_, height_};
    float radius = look_->corner.sheet, gap = look_->size.regionGap;
    FillShape(panel, radius, ground_.get());
    if (auto rim = Fade(bloom::RimStops(*look_, height_, radius), height_)) {
        StrokeShape(Grown(panel, -0.5f), radius - 0.5f, rim.get(), 1.f);
    }
    if (const auto* region = SheetRegion()) {
        DrawSurface({gap, gap, width_ - gap, regionEnd_}, look_->corner.outer, *region);
    }
}

// Something that lies on the panel, as bloom_look.h describes a Surface. Its shadows fall round it
// and not under it, so the bare panel is put back where it goes: what casts one lies on no region.
void Switcher::DrawSurface(const D2D1_RECT_F& r, float radius, const bloom::Surface& surface) {
    float height = r.bottom - r.top;
    if (context_ && surface.outside[0].colour >> 24) {
        for (const bloom::Cast& cast : surface.outside) DrawShadow(r, radius, cast);
        Replace(r, radius, ground_.get());
    }
    if (auto fill = Fade(bloom::FillStops(surface.fill), height)) FillShape(r, radius, fill.get());
    if (!surface.Lined()) return;
    if (auto line = Fade(bloom::RimStops(surface.rim, height, radius), height)) {
        StrokeShape(Grown(r, -0.5f), radius - 0.5f, line.get(), 1.f);
    }
}

// Reads only icons already loaded (LoadIcons): nothing in here may let a message in. Returns what the target's EndDraw
// said.
HRESULT Switcher::Draw() {
    target_->BeginDraw();
    target_->Clear(Color(0));
    target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);

    ink_ = nullptr;
    target_->CreateSolidColorBrush(Color(Shown().text), ink_.put());
    // The panel is see-through only over its glass: with nothing to blur what is behind, it is solid.
    ground_ = Fade(bloom::FillStops(frosted_ ? seeThrough_.panel : look_->solid), height_);
    if (ink_ && ground_) {
        DrawPanel();
        const int count = static_cast<int>(cells_.size()), chosen = selected_ - first_, hover = hover_ - first_;
        if (hover >= 0 && hover < count && hover != chosen) {
            const auto& at = cells_[hover].at;
            ink_->SetColor(Color(look_->plane1));
            FillShape(at, cellRadius_, ink_.get());
            ink_->SetColor(Color(look_->line));
            StrokeShape(Grown(at, -0.5f), cellRadius_ - 0.5f, ink_.get(), 1.f);
        }
        if (chosen >= 0 && chosen < count) {
            const auto& at = cells_[chosen].at;
            ink_->SetColor(Color(look_->selected));
            FillShape(at, cellRadius_, ink_.get());
            ink_->SetColor(Color(ring_));
            StrokeShape(Grown(at, -kRing / 2), cellRadius_ - kRing / 2, ink_.get(), kRing);
        }
        for (int i = 0; i < count; i++) {
            if (Previews()) {
                DrawPreview(i);
                continue;
            }
            const Entry& e = entries_[first_ + i];
            const Cell& cell = cells_[i];
            DrawIcon(e.icon.get(), cell.picture);
            if (options_.titles == Titles::all) {
                float top = cell.picture.bottom + kIconNameGap;
                DrawName(e, nullptr,
                         {cell.at.left + kIconNameInset, top, cell.at.right - kIconNameInset, top + NameHeight()}, true,
                         NameInk(i == chosen));
            }
        }
        if (under_ > 0) {
            const Entry& e = entries_[selected_];
            float inset = look_->corner.sheet;
            DrawName(e, Previews() ? e.icon.get() : nullptr, {inset, under_, width_ - inset, under_ + NameHeight()},
                     true, Shown().text);
        }
    }
    HRESULT ended = target_->EndDraw();
    return ink_ && ground_ ? ended : D2DERR_RECREATE_TARGET;  // without its brushes nothing was drawn
}

// Lays the panel out for the windows listed: its look, its monitor and its place there. Makes nothing.
RECT Switcher::Plan() {
    Dress(CurrentBloomLook(options_.look), DarkTheme(options_.theme));
    HMONITOR monitor = GetAltTabTargetMonitor();
    if (!monitor) monitor = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    monitor_ = monitor;
    return Layout(monitor);
}

void FreshInput();

// Makes everything for one opening and shows the panel once painted, without activating it.
bool Switcher::Open(Parts& parts) {
    RECT r = Plan();
    PlaceCells();
    iconWait_ = kIconWaitAll;
    if (!Make()) return false;
    // Buffered painting for this opening only: uxtheme keeps the thread's buffer, as large
    // as the panel, until it is let go, which Close does on every way out of an opening.
    if (!buffered_) buffered_ = SUCCEEDED(BufferedPaintInit());
    HINSTANCE module = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = Proc;
    wc.hInstance = module;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);  // fails harmlessly when it is there from the last opening
    FreshInput();
    hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName, L"", WS_POPUP, r.left,
                            r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, module,
                            this);
    if (!hwnd_) return false;
    ApplyBackdrop();
    ShowThumbnails();
    // Hidden from the screen until its first frame is there.
    BOOL cloak = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_CLOAK, &cloak, sizeof(cloak));
    ShowWindow(hwnd_, SW_SHOWNA);
    parts.Done(L"make");
    UpdateWindow(hwnd_);
    parts.Done(L"draw");
    // Painted: out at once, before it is made active, which may wait on a busy front window.
    // Window previews first take a frame of DWM's, else their boxes would show empty for one.
    GdiFlush();
    if (!thumbnails_.empty()) DwmFlush();
    cloak = FALSE;
    DwmSetWindowAttribute(hwnd_, DWMWA_CLOAK, &cloak, sizeof(cloak));
    parts.Done(L"frame");
    // A click let in while the first frame's icons loaded may have closed it already, or a target
    // that would not draw it.
    if (!hwnd_) return false;
    // The glass and the shadow follow the panel's first frame, which so waits for neither. The
    // panel is solid until its glass is there (kFrosted).
    ShowGlass();
    ShowShadow();
    parts.Done(L"glass");
    return true;
}

void Switcher::Start(bool back, bool win) {
    if (hwnd_) return;
    Parts parts;
    parts.Done(L"wait");
    options_ = CurrentOptions();
    entries_ = ListWindows(win, nullptr);
    parts.Done(L"list");
    if (entries_.empty()) {
        g_active = false;
        return;
    }
    // Windows starts on the window before the one in front.
    HWND front = GetForegroundWindow();
    int n = static_cast<int>(entries_.size());
    selected_ = entries_[0].hwnd == front && n > 1 ? 1 : 0;
    if (back) selected_ = n - 1;
    hover_ = -1;
    before_ = front;

    // Alt already up: a quick Alt+Tab switches without making anything.
    if (GetAsyncKeyState(VK_MENU) >= 0) {
        if (TakeWaiting()) Activate(entries_[selected_].hwnd, true);
        parts.Done(L"switch");
        Close();
        return;
    }
    if (!Open(parts)) {
        Close();
        return;
    }
    // Active, as Windows' switcher is, so that it closes when another window takes over.
    Activate(hwnd_, false);
    parts.Done(L"front");
    if (hwnd_) SetTimer(hwnd_, kAltTimer, 50, nullptr);
}

// The entry `delta` on from the chosen one, round the list's ends.
int Switcher::Stepped(int delta) const {
    int n = static_cast<int>(entries_.size());
    return ((selected_ + delta) % n + n) % n;
}

void Switcher::Step(int delta) {
    selected_ = Stepped(delta);
    if (selected_ < first_ || selected_ >= first_ + static_cast<int>(cells_.size())) {
        PlaceCells();
        ShowThumbnails();  // the new page's windows
        HoverAtCursor();
    }
    InvalidateRect(hwnd_, nullptr, FALSE);
}

// index < 0: the selected one.
void Switcher::Commit(int index) {
    Parts parts;
    parts.Done(L"wait");
    HWND target = entries_[index < 0 ? selected_ : index].hwnd;
    switching_ = true;
    if (IsWindow(target)) Activate(target, true);
    parts.Done(L"switch");
    Close();
}

void Switcher::Cancel() {
    switching_ = true;
    if (before_ && IsWindow(before_)) Activate(before_, false);
    Close();
}

// Lets go of everything the opening made.
void Switcher::Close() {
    EndPress();
    DropThumbnails();
    if (HWND w = hwnd_) {
        hwnd_ = nullptr;  // the window's last messages go to DefWindowProc
        DestroyWindow(w);  // its timers and the close button's window go with it
    }
    if (HWND shadow = std::exchange(shadow_, nullptr)) DestroyWindow(shadow);
    frost_.Hide();
    frosted_ = false;
    button_ = nullptr;
    buttonHot_ = false;
    hover_ = -1;
    std::vector<HWND>().swap(closing_);
    Free();
    // With the window and the target that drew through it gone nothing paints: the
    // thread's paint buffer goes now, not with the thread.
    if (std::exchange(buffered_, false)) BufferedPaintUnInit();
    std::vector<Entry>().swap(entries_);
    std::vector<Cell>().swap(cells_);
    monitor_ = nullptr;
    before_ = nullptr;
    switching_ = false;
    g_active = false;
}

// The thread's end.
void Switcher::Stop() {
    Close();
    frost_.Stop();
}

// pt in client pixels.
int Switcher::HitTest(POINT pt) const {
    float scale = dpi_ / 96;
    float x = pt.x / scale, y = pt.y / scale;
    for (size_t i = 0; i < cells_.size(); i++) {
        const D2D1_RECT_F& c = cells_[i].at;
        if (x >= c.left && x < c.right && y >= c.top && y < c.bottom) {
            return first_ + static_cast<int>(i);
        }
    }
    return -1;
}

// pt in client pixels.
Switcher::Press Switcher::PressAt(POINT pt, bool right) const {
    int hit = HitTest(pt);
    if (hit < 0) return {};
    return {entries_[hit].hwnd, OnButton(hit, pt), right};
}

// A mouse button came up at pt: what it clicked, which is what it went down on, or nothing when
// it went down elsewhere. A step to another page may have moved another window under a mouse that
// did not move.
Switcher::Press Switcher::Released(POINT pt, bool right) {
    Press now = PressAt(pt, right);
    if (press_ != now) now = {};
    EndPress();
    return now;
}

void Switcher::EndPress() {
    if (std::exchange(press_, {}).onButton && hwnd_ && GetCapture() == hwnd_) ReleaseCapture();
}

// ---- the glass and the shadow -----------------------------------------------------------

// The glass right under the panel, where Bloom's glass is on (pill.glass, Windows'
// transparency effects) and Windows draws one. Without it the panel stays solid.
void Switcher::ShowGlass() {
    if (!hwnd_ || !glass_ || WindowsBuild() < kGlassBuild) return;
    if (!frost_.Show(hwnd_, kClassName, reinterpret_cast<HINSTANCE>(&__ImageBase), kFrosted,
                     look_->corner.sheet * dpi_ / 96, seeThrough_) &&
        std::exchange(frosted_, false)) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

// The glass right under the panel and the shadow right under the glass.
void Switcher::Stack() {
    HWND above = hwnd_;
    for (HWND w : {frost_.Window(), shadow_}) {
        if (!w) continue;
        SetWindowPos(w, above, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        above = w;
    }
}

// How many pixels past the panel's sides its shadows reach.
int Switcher::ShadowRoom() const {
    float room = 0;
    for (const bloom::Cast& c : {look_->wide, look_->foot}) room = std::max(room, c.down + c.blur + c.spread);
    return static_cast<int>(std::ceil(room * dpi_ / 96));
}

// The panel's shadows alone, `room` DIPs into the target: nothing where the panel is, so that
// its glass does not blur them in, but for the pixel under its smoothed edge.
HRESULT Switcher::DrawPanelShadow(float room) {
    com_ptr<ID2D1SolidColorBrush> none;
    if (HRESULT made = target_->CreateSolidColorBrush(Color(0), none.put()); FAILED(made)) return made;
    D2D1_RECT_F r{room, room, room + width_, room + height_};
    float radius = look_->corner.sheet;
    target_->BeginDraw();
    target_->Clear(Color(0));
    DrawShadow(r, radius, look_->wide);
    DrawShadow(r, radius, look_->foot);
    Replace(Grown(r, -1), radius - 1, none.get());
    return target_->EndDraw();
}

// The panel's shadows, on a window of their own under the panel's and its glass's that the
// mouse goes through. The panel's window stays the size of the panel that way, so a click
// beside the panel still lands on what is there. They are drawn once for a panel's size and
// handed to the window; nothing of them is kept here.
void Switcher::ShowShadow() {
    if (!hwnd_ || !target_ || !context_) return;
    RECT panel{};
    GetWindowRect(hwnd_, &panel);
    int room = ShadowRoom();
    int w = panel.right - panel.left + 2 * room, h = panel.bottom - panel.top + 2 * room;
    if (!shadow_) {
        shadow_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW |
                                      WS_EX_NOACTIVATE | WS_EX_TOPMOST,
                                  kClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                  reinterpret_cast<HINSTANCE>(&__ImageBase), nullptr);
        if (!shadow_) return;
    }
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(bi.bmiHeader), w, -h, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP dib = dc ? CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0) : nullptr;
    if (dib) {
        HGDIOBJ old = SelectObject(dc, dib);
        RECT rc{0, 0, w, h};
        if (!DrawInto(dc, rc, [&] { return DrawPanelShadow(room * 96 / dpi_); })) {
            PostMessageW(hwnd_, kGiveUp, 0, 0);
        } else {
            GdiFlush();
            POINT to{panel.left - room, panel.top - room}, from{};
            SIZE extent{w, h};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(shadow_, screen, &to, &extent, dc, &from, 0, &blend, ULW_ALPHA);
            SetWindowPos(shadow_, frost_.Window() ? frost_.Window() : hwnd_, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
        SelectObject(dc, old);
        DeleteObject(dib);
    }
    if (dc) DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

// ---- closing windows -------------------------------------------------------------------

void Switcher::TrackLeave() {
    if (!hwnd_ || hover_ < 0) return;
    TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd_, 0};
    TrackMouseEvent(&track);
}

// The window under the mouse (pt in client pixels, off the panel for none): its cell lit
// and its close button out, the button lit while the mouse is on it. again: the cells
// moved, so the button goes where they are now.
void Switcher::Hover(POINT pt, bool again) {
    int hit = HitTest(pt);
    bool hot = hit >= 0 && OnButton(hit, pt);
    if (press_.onButton && (!hot || entries_[hit].hwnd != press_.window)) EndPress();
    if (hit != hover_) {
        hover_ = hit;
        TrackLeave();
        InvalidateRect(hwnd_, nullptr, FALSE);
        again = true;
    }
    if (again || hot != buttonHot_) {
        buttonHot_ = hot;
        ShowButton();
    }
}

// After the cells moved under a mouse that may not move.
void Switcher::HoverAtCursor() {
    POINT pt{};
    RECT client{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd_, &pt);
    GetClientRect(hwnd_, &client);
    if (!PtInRect(&client, pt)) pt = {-1, -1};
    Hover(pt, true);
}

// A cell's close button, in DIPs: in the top right corner of an icon's cell or of a preview's box.
D2D1_RECT_F Switcher::ButtonAt(size_t cell) const {
    const D2D1_RECT_F& in = Previews() ? cells_[cell].picture : cells_[cell].at;
    float side = (Previews() ? kPreviewButton : kIconButton)[options_.size];
    float inset = Previews() ? kPreviewButtonInset : kButtonInset;
    return {in.right - inset - side, in.top + inset, in.right - inset, in.top + inset + side};
}

// pt in client pixels; the button takes a little more than it shows, round its corners too.
bool Switcher::OnButton(int index, POINT pt) const {
    int i = index - first_;
    if (i < 0 || i >= static_cast<int>(cells_.size())) return false;
    const D2D1_RECT_F b = ButtonAt(i);
    float half = (b.right - b.left) / 2, corner = bloom::Corner(*look_, 2 * half), scale = dpi_ / 96;
    float dx = std::abs(pt.x / scale - b.left - half) - (half - corner);
    float dy = std::abs(pt.y / scale - b.top - half) - (half - corner);
    return std::hypot(std::max(dx, 0.f), std::max(dy, 0.f)) <= corner + kButtonGrace;
}

// A cross on Bloom's button, made solid as it lies on a picture of any color, with an edge of its
// cross's color, and red while the mouse is on it, as for anything that cannot be undone.
void Switcher::DrawButton(const D2D1_RECT_F& at, bool hot) {
    constexpr double kEdge = 0.15;
    com_ptr<ID2D1SolidColorBrush> brush;
    const auto& look = Shown();
    uint32_t fill = hot ? look.dangerFill : bloom::Over(bloom::At(look.control.fill, 0.5), look.solid.top);
    target_->CreateSolidColorBrush(Color(fill), brush.put());
    if (!brush) return;
    const float half = (at.right - at.left) / 2, corner = bloom::Corner(look, 2 * half);
    target_->FillRoundedRectangle({at, corner, corner}, brush.get());
    if (!hot) {
        brush->SetColor(Color(bloom::Faded(look.text, kEdge)));
        target_->DrawRoundedRectangle({Grown(at, -0.5f), corner - 0.5f, corner - 0.5f}, brush.get(), 1.f);
    }
    brush->SetColor(Color(hot ? look.dangerInk : look.text));
    const D2D1_POINT_2F center{at.left + half, at.top + half};
    float a = half * kCrossArm;
    target_->DrawLine({center.x - a, center.y - a}, {center.x + a, center.y + a}, brush.get(),
                      kCrossWidth, round_.get());
    target_->DrawLine({center.x - a, center.y + a}, {center.x + a, center.y - a}, brush.get(),
                      kCrossWidth, round_.get());
}

// The close button sits in a small window of its own above the switcher's: DWM draws the
// window previews over the switcher's own pixels, and the button has to show above them.
// The switcher handles the mouse for both windows (Proc, OnButton).
// It is made on the first hover and goes with the switcher's window.
void Switcher::ShowButton() {
    int i = hover_ - first_;
    if (hover_ < 0 || i < 0 || i >= static_cast<int>(cells_.size()) || !target_) {
        if (button_) ShowWindow(button_, SW_HIDE);
        return;
    }
    const D2D1_RECT_F b = ButtonAt(i);
    float scale = dpi_ / 96;
    // The button's square in pixels, with a pixel to spare all round for its smoothed edge.
    int x = static_cast<int>(std::floor(b.left * scale)) - 1;
    int y = static_cast<int>(std::floor(b.top * scale)) - 1;
    int size = static_cast<int>(std::ceil((b.right - b.left) * scale)) + 3;
    if (!button_) {
        button_ = CreateWindowExW(
            WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, kClassName, L"",
            WS_POPUP, 0, 0, 0, 0, hwnd_, nullptr, reinterpret_cast<HINSTANCE>(&__ImageBase), this);
        if (!button_) return;
    }
    HDC screen = GetDC(nullptr);
    // The DC and its bitmap stay for the opening (Free lets them go): every hover change
    // draws on them again, cleared first. The bitmap is made anew only for another size.
    if (!buttonDc_) buttonDc_ = CreateCompatibleDC(screen);
    if (buttonDc_ && (!buttonDib_ || buttonSize_ != size)) {
        if (buttonDib_) {
            SelectObject(buttonDc_, buttonOld_);
            DeleteObject(buttonDib_);
            buttonDib_ = nullptr;
            buttonOld_ = nullptr;
        }
        BITMAPINFO bi{};
        bi.bmiHeader = {sizeof(bi.bmiHeader), size, -size, 1, 32, BI_RGB};
        void* bits = nullptr;
        buttonDib_ = CreateDIBSection(buttonDc_, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (buttonDib_) {
            buttonOld_ = SelectObject(buttonDc_, buttonDib_);
            buttonSize_ = size;
        }
    }
    if (buttonDib_) {
        HDC dc = buttonDc_;
        RECT rc{0, 0, size, size};
        auto draw = [&] {
            target_->BeginDraw();
            target_->Clear(Color(0));
            DrawButton({b.left - x / scale, b.top - y / scale, b.right - x / scale, b.bottom - y / scale}, buttonHot_);
            return target_->EndDraw();
        };
        if (!DrawInto(dc, rc, draw)) {
            PostMessageW(hwnd_, kGiveUp, 0, 0);
        } else {
            GdiFlush();
            POINT at{x, y}, from{};
            ClientToScreen(hwnd_, &at);
            SIZE extent{size, size};
            BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
            UpdateLayeredWindow(button_, screen, &at, &extent, dc, &from, 0, &blend, ULW_ALPHA);
            SetWindowPos(button_, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
    ReleaseDC(nullptr, screen);
}

// Asks a window to close as the taskbar's "Close window" does, so a program with unsaved
// work can ask first; nothing is ended by force. An elevated window does not take the
// message from Explorer. The window leaves the panel once it is gone (DropClosed).
void Switcher::CloseWindowAt(int index) {
    if (index < 0 || index >= static_cast<int>(entries_.size())) return;
    HWND w = entries_[index].hwnd;
    if (!PostMessageW(w, WM_SYSCOMMAND, SC_CLOSE, 0)) return;
    if (std::find(closing_.begin(), closing_.end(), w) == closing_.end()) closing_.push_back(w);
    closingSince_ = GetTickCount64();
    if (hwnd_) SetTimer(hwnd_, kCloseTimer, kCloseCheckMs, nullptr);  // no panel yet: none to take it off (TakeWaiting)
}

// Takes the windows that closed (or hid, as programs that stay in the tray do) off the
// panel and lays it out again for the rest; with none left the switcher closes.
void Switcher::DropClosed() {
    bool dropped = false;
    std::erase_if(closing_, [&](HWND w) {
        DWORD cloaked = 0;
        if (IsWindow(w) && IsWindowVisible(w) &&
            !(SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
              cloaked)) {
            return false;
        }
        auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const Entry& e) { return e.hwnd == w; });
        if (it != entries_.end()) {
            if (it - entries_.begin() < selected_) selected_--;
            entries_.erase(it);
            dropped = true;
        }
        sources_.erase(w);  // a later window may come with the same handle
        return true;
    });
    if (closing_.empty() || GetTickCount64() - closingSince_ > kCloseWaitMs) {
        closing_.clear();
        KillTimer(hwnd_, kCloseTimer);
    }
    if (!dropped) return;
    if (entries_.empty()) {
        Cancel();
        return;
    }
    selected_ = std::min(selected_, static_cast<int>(entries_.size()) - 1);
    Relayout();
}

// ---- threads ---------------------------------------------------------------------------

// The switcher runs on a thread of its own and the hook on another, so that listing
// windows and loading icons never holds up the keyboard. While the switcher is closed
// both threads only wait for messages.
HANDLE g_uiThread, g_hookThread;
DWORD g_uiThreadId, g_hookThreadId;
std::atomic<bool> g_stopping;
constexpr DWORD kThreadWaitMs = 5000;
// The switcher thread's message-only window, there from before the hook starts until the
// thread ends. Messages go to it rather than to the thread: a modal loop on that thread
// (the shell calls in IconFor) hands window messages on but drops thread messages, which
// would lose an Esc, a Delete or the stop.
std::atomic<HWND> g_uiWindow;
constexpr wchar_t kQueueClassName[] = L"AltTabPerMonitor.Queue";

// To the thread itself only when its window could not be made.
bool Post(UINT msg, WPARAM wp = 0, LPARAM lp = 0) {
    if (HWND w = g_uiWindow) return PostMessageW(w, msg, wp, lp);
    DWORD id = g_uiThreadId;
    return id && PostThreadMessageW(id, msg, wp, lp);
}

// While Alt is held, Windows can lose the mouse of a thread whose topmost window comes to the front and goes again
// (about once in a hundred, Windows 11 26300): from then on no window of that thread gets a mouse message. The fault
// lies in the thread's input, and a thread that joins another's and leaves it gets a new one. The hook thread has no
// window that this could touch.
void FreshInput() {
    const DWORD me = GetCurrentThreadId(), other = g_hookThreadId;
    if (other && AttachThreadInput(me, other, TRUE)) AttachThreadInput(me, other, FALSE);
}

// Applies the keys pressed while the windows were listed, when Alt is up again before a panel is made. The hook posts a
// key before Windows counts it, so once Alt reads as up all that was pressed before it is in the queue. They count in
// their order up to the one that takes the choice: Alt itself, unless the hook missed it. False after Escape, when
// nothing is chosen.
bool Switcher::TakeWaiting() {
    MSG msg;
    HWND from = g_uiWindow;
    if (!from) from = reinterpret_cast<HWND>(-1);  // the thread's own messages, as Post sends
    while (PeekMessageW(&msg, from, kStep, kClose, PM_REMOVE)) {
        switch (msg.message) {
            case kStep:
                if (msg.lParam & 1) Plan();  // for the columns a row has
                selected_ = Stepped(static_cast<int>(msg.wParam) * ((msg.lParam & 1) ? cols_ : 1));
                break;
            case kCommit:
                return true;
            case kCancel:
                return false;
            case kClose:
                CloseSelected();
                break;
            case WM_QUIT:  // comes whatever is asked for, and is for the thread's own loop
                PostQuitMessage(0);
                return false;
        }
    }
    return true;
}

bool Down(int vk) {
    return GetAsyncKeyState(vk) < 0;
}

// Takes a key for the switcher (true) or lets it through.
bool OnKey(WPARAM msg, const KBDLLHOOKSTRUCT& k) {
    if (g_stopping) return false;
    bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
    if (k.vkCode == VK_TAB && down) {
        if (!g_active) {
            if (!Down(VK_MENU) || Down(VK_CONTROL) || !g_uiThreadId) return false;
            g_active = true;
            // A full queue: Windows' own switcher gets the Tab instead.
            if (!Post(kStart, Down(VK_SHIFT), Down(VK_LWIN) || Down(VK_RWIN))) {
                g_active = false;
                return false;
            }
            return true;
        }
        // With Alt up the switcher is on its way out: the Tab reaches the program in front,
        // as the keys below do.
        if (!Down(VK_MENU)) return false;
        // Ctrl is read now, as the start rule above reads it: a Tab pressed with Ctrl down
        // steps an open switcher but must not start one, even if Ctrl is let go first.
        Post(kStep, static_cast<WPARAM>(Down(VK_SHIFT) ? -1 : 1), Down(VK_CONTROL) ? 0 : 2);
        return true;
    }
    if (!g_active) return false;
    switch (k.vkCode) {
        case VK_MENU:
        case VK_LMENU:
        case VK_RMENU:
            if (!down) Post(kCommit);
            return false;  // Alt itself goes through
    }
    // With Alt up the switcher is on its way out (the Commit above, or its Alt timer); if
    // its thread is held up meanwhile, the keys still reach the program in front.
    if (!Down(VK_MENU)) return false;
    switch (k.vkCode) {
        case VK_ESCAPE:
            if (down) Post(kCancel);
            return true;
        case VK_DELETE:  // closes the chosen window, as in Windows' switcher
            if (down) Post(kClose);
            return true;
        case VK_RETURN:
        case VK_SPACE:
            if (down) Post(kCommit);
            return true;
        case VK_LEFT:
        case VK_RIGHT:
            if (down) Post(kStep, static_cast<WPARAM>(k.vkCode == VK_LEFT ? -1 : 1));
            return true;
        case VK_UP:
        case VK_DOWN:
            if (down) Post(kStep, static_cast<WPARAM>(k.vkCode == VK_UP ? -1 : 1), 1);
            return true;
    }
    return false;
}

LRESULT CALLBACK KeyboardHook(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION) {
        const auto& k = *reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);
        if (!(k.flags & LLKHF_INJECTED) && OnKey(wp, k)) return 1;
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

DWORD WINAPI HookThread(void* signal) {
    winrt::handle ready{signal};
    if (g_stopping) return 0;
    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardHook,
                                   reinterpret_cast<HINSTANCE>(&__ImageBase), 0);
    if (!hook) {
        Wh_Log(L"keyboard hook failed: %u", GetLastError());
        return 1;
    }
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);  // the queue Stop posts to
    SetEvent(ready.get());
    ready.close();
    while (!g_stopping && GetMessageW(&msg, nullptr, 0, 0) > 0) {
    }
    if (hook) UnhookWindowsHookEx(hook);
    return 0;
}

// The switcher's messages, from its window or, without one, the thread's queue.
void OnUiMessage(Switcher& switcher, UINT msg, WPARAM wp, LPARAM lp) try {
    switch (msg) {
        case kStart:
            switcher.Start(wp != 0, lp != 0);
            break;
        case kStep:
            if (switcher.IsOpen()) {
                switcher.Step(static_cast<int>(wp) * ((lp & 1) ? switcher.Cols() : 1));
            } else if ((lp & 2) && Down(VK_MENU) && !Down(VK_CONTROL)) {
                // A second Alt+Tab pressed before the first one's switch was done: the hook
                // still saw the switcher on and sent its Tab as a step, so it starts one.
                // Only a Tab does: an arrow key is not a way to open it. With Ctrl down it
                // is Windows' own switcher's key (or AltGr), which the hook never starts on.
                // Set first, as the hook does, so that the next Tab steps it.
                g_active = true;
                switcher.Start(static_cast<int>(wp) < 0, Down(VK_LWIN) || Down(VK_RWIN));
            }
            break;
        case kCommit:
            if (switcher.IsOpen()) switcher.Commit(-1);
            break;
        case kCancel:
            if (switcher.IsOpen()) switcher.Cancel();
            break;
        case kClose:
            if (switcher.IsOpen()) switcher.CloseSelected();
            break;
    }
} catch (...) {
    switcher.Close();
    Wh_Log(L"switcher message %u failed", msg);
}

LRESULT CALLBACK QueueProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    }
    // The stop may come inside a modal loop: WM_QUIT ends that loop first, then the
    // thread's own.
    if (msg == kStopUi) {
        PostQuitMessage(0);
        return 0;
    }
    auto* switcher = reinterpret_cast<Switcher*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (switcher && msg >= kStart && msg <= kClose) {
        OnUiMessage(*switcher, msg, wp, lp);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

DWORD WINAPI UiThread(void* signal) {
    winrt::handle ready{signal};
    if (g_stopping) return 0;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    Switcher switcher;
    // The order windows are used in (g_used), from the one in front now. The events come
    // as messages to this thread.
    g_used.clear();
    if (HWND front = GetForegroundWindow()) g_used.push_back(RootOwner(front));
    HWINEVENTHOOK events[] = {
        SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, OnWindowEvent,
                        0, 0, WINEVENT_OUTOFCONTEXT),
        SetWinEventHook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZESTART, nullptr,
                        OnWindowEvent, 0, 0, WINEVENT_OUTOFCONTEXT),
    };
    HINSTANCE module = reinterpret_cast<HINSTANCE>(&__ImageBase);
    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc = QueueProc;
    wc.hInstance = module;
    wc.lpszClassName = kQueueClassName;
    RegisterClassExW(&wc);
    g_uiWindow = CreateWindowExW(0, kQueueClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, module, &switcher);
    if (!g_uiWindow) Wh_Log(L"message window failed: %u", GetLastError());
    MSG msg;
    PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);  // the queue the hook posts to
    SetEvent(ready.get());
    ready.close();
    while (!g_stopping && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd) {
            DispatchMessageW(&msg);
            continue;
        }
        if (msg.message == kStopUi) break;
        OnUiMessage(switcher, msg.message, msg.wParam, msg.lParam);
    }
    if (HWND w = g_uiWindow.exchange(nullptr)) DestroyWindow(w);
    for (HWINEVENTHOOK h : events) {
        if (h) UnhookWinEvent(h);
    }
    std::vector<HWND>().swap(g_used);
    switcher.Stop();
    UnregisterClassW(kClassName, module);
    UnregisterClassW(kQueueClassName, module);
    g_active = false;
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}

// Starts a thread and waits until its message queue is there. It goes ahead of whatever keeps the processors
// busy: every key pressed on the PC waits for the hook to let it through. Both threads do, as a key goes from one to
// the other, and each runs only for the moment a key or a window's change takes.
bool StartThread(LPTHREAD_START_ROUTINE proc, HANDLE& thread, DWORD& id) {
    // Each thread owns its signal, even if the caller times out before the thread starts.
    winrt::handle ready{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    HANDLE signal = nullptr;
    if (!ready ||
        !DuplicateHandle(GetCurrentProcess(), ready.get(), GetCurrentProcess(), &signal, EVENT_MODIFY_STATE, FALSE, 0))
        return false;
    thread = CreateThread(nullptr, 0, proc, signal, 0, &id);
    if (!thread) {
        CloseHandle(signal);
        return false;
    }
    SetThreadPriority(thread, THREAD_PRIORITY_TIME_CRITICAL);
    HANDLE waits[] = {ready.get(), thread};
    return WaitForMultipleObjects(2, waits, FALSE, kThreadWaitMs) == WAIT_OBJECT_0;
}

// Ask both queues first, then wait once. A thread late to make its queue sees
// g_stopping before it waits. Never start another pair over one still on its way out.
bool Stop() {
    g_stopping = true;
    HANDLE threads[2];
    DWORD n = 0;
    if (g_hookThread) {
        threads[n++] = g_hookThread;
        if (WaitForSingleObject(g_hookThread, 0) == WAIT_TIMEOUT) PostThreadMessageW(g_hookThreadId, WM_QUIT, 0, 0);
    }
    if (g_uiThread) {
        threads[n++] = g_uiThread;
        if (WaitForSingleObject(g_uiThread, 0) == WAIT_TIMEOUT) {
            HWND window = g_uiWindow;
            if (!window || !PostMessageW(window, kStopUi, 0, 0)) PostThreadMessageW(g_uiThreadId, kStopUi, 0, 0);
        }
    }
    if (n && WaitForMultipleObjects(n, threads, TRUE, kThreadWaitMs) != WAIT_OBJECT_0) {
        Wh_Log(L"switcher still stopping");
        return false;
    }
    for (DWORD i = 0; i < n; ++i) CloseHandle(threads[i]);
    g_hookThread = g_uiThread = nullptr;
    g_hookThreadId = g_uiThreadId = 0;
    return true;
}

void Start() {
    if (g_uiThread && (!g_stopping || !Stop())) return;
    g_stopping = false;
    if (!StartThread(UiThread, g_uiThread, g_uiThreadId) || !StartThread(HookThread, g_hookThread, g_hookThreadId))
        Stop();
}

// Runs the switcher while the settings ask for it.
void Apply() {
    Options o = ReadOptions();
    {
        std::lock_guard lock(g_optionsLock);
        g_options = o;
    }
    if (o.style != Style::windows) {
        Start();
    } else {
        Stop();
    }
}

}  // namespace sw

BOOL Wh_ModInit() {
    // The runtime may also be put into other shell processes (ShellHost.exe) and loads the
    // mod there too; the switcher and its keyboard hook belong to explorer alone, so
    // anywhere else the mod declines to load before hooking anything.
    wchar_t path[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    const wchar_t* name = n > 0 && n < MAX_PATH ? wcsrchr(path, L'\\') : nullptr;
    if (!name || _wcsicmp(name + 1, L"explorer.exe") != 0) {
        Wh_Log(L"not explorer: the switcher stays off here");
        return FALSE;
    }
    if (!AltTabPerMonitor_ModInit()) return FALSE;
    sw::Apply();
    return TRUE;
}

void Wh_ModUninit() {
    if (!sw::Stop()) throw winrt::hresult_error(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
}

void Wh_ModSettingsChanged() {
    AltTabPerMonitor_ModSettingsChanged();
    sw::Apply();
}
