// SPDX-License-Identifier: GPL-3.0-only
//
// Alt+Tab per monitor: the glass under the switcher's panel. What is behind the panel,
// blurred by Windows (the host backdrop), takes the colors and the light of the theme's frost
// (bloom::Frost), as behind Bloom's own windows: a bright window behind a dark panel comes out
// dark while its color still shows. The panel is drawn over it see-through, and past
// bloom::kFrosted of Bloom's transparency so is the glass itself (bloom::Look::haze). The glass is
// a composition visual in a window of its own right under the panel's, since composition draws
// over a window's own pixels and never under them.

#pragma once

#include <windows.h>

#include <dwmapi.h>

#include <utility>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/base.h>

#include "bloom_frost.h"
#include "bloom_look.h"

// CoreMessaging's CreateDispatcherQueueController, declared here: <dispatcherqueue.h>
// brings in windows.system.h, which llvm-mingw's headers fail to compile.
enum DISPATCHERQUEUE_THREAD_APARTMENTTYPE { DQTAT_COM_NONE = 0, DQTAT_COM_ASTA = 1, DQTAT_COM_STA = 2 };
enum DISPATCHERQUEUE_THREAD_TYPE { DQTYPE_THREAD_DEDICATED = 1, DQTYPE_THREAD_CURRENT = 2 };
struct DispatcherQueueOptions {
    DWORD dwSize;
    DISPATCHERQUEUE_THREAD_TYPE threadType;
    DISPATCHERQUEUE_THREAD_APARTMENTTYPE apartmentType;
};
extern "C" HRESULT WINAPI CreateDispatcherQueueController(DispatcherQueueOptions options, void** controller);

namespace sw::glass {

// windows.ui.composition.interop.h of the Windows SDK, which llvm-mingw does not have.
#undef INTERFACE
#define INTERFACE ICompositorDesktopInterop
DECLARE_INTERFACE_IID_(ICompositorDesktopInterop, IUnknown, "29E691FA-4567-4DCA-B319-D0F207EB6807") {
    STDMETHOD(CreateDesktopWindowTarget)(HWND hwnd, BOOL isTopmost, void** result) PURE;
    STDMETHOD(EnsureOnThread)(DWORD threadId) PURE;
};
#undef INTERFACE

}  // namespace sw::glass

template <>
inline constexpr winrt::guid winrt::impl::guid_v<sw::glass::ICompositorDesktopInterop>{
    0x29E691FA,
    0x4567,
    0x4DCA,
    {0xB3, 0x19, 0xD0, 0xF2, 0x07, 0xEB, 0x68, 0x07}};

namespace sw::glass {

namespace wf = winrt::Windows::Foundation;
namespace wuc = winrt::Windows::UI::Composition;

// The glass under one panel. Its window and all it draws with are made for an opening
// (Show) and let go when the opening ends (Hide); the thread's dispatcher queue, which
// composition works through and which cannot be taken down between two openings, stays
// until the thread ends (Stop). Once making it failed it is not tried again.
class Glass {
public:
    // The glass's window, right under the panel's; null while there is none.
    HWND Window() const { return hwnd_; }

    // Puts the glass right under `panel`, as large as its window, with corners of `radius`
    // pixels. The first time in an opening it posts `taken` to the panel once composition
    // has taken the glass: until then nothing of it is on the screen. False when there is
    // no glass to be had.
    bool Show(HWND panel, PCWSTR windowClass, HINSTANCE module, UINT taken, float radius, const bloom::Look& look) {
        if (broken_) return false;
        try {
            RECT at{};
            GetWindowRect(panel, &at);
            float w = static_cast<float>(at.right - at.left);
            float h = static_cast<float>(at.bottom - at.top);
            bool made = !hwnd_;
            if (made) Make(windowClass, module, look);
            sprite_.Size({w, h});
            shape_.Size({w, h});
            shape_.CornerRadius({radius, radius});
            SetWindowPos(hwnd_, panel, at.left, at.top, at.right - at.left, at.bottom - at.top,
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
            if (made) {
                comp_.RequestCommitAsync().Completed(
                    [panel, taken](auto&&, auto&&) { PostMessageW(panel, taken, 0, 0); });
            }
            return true;
        } catch (...) {
            Wh_Log(L"no glass (0x%08X): the panel stays solid", static_cast<unsigned>(winrt::to_hresult()));
            Hide();
            broken_ = true;
            return false;
        }
    }

    // The opening's end.
    void Hide() {
        try {
            if (target_) target_.Root(nullptr);
        } catch (...) {
        }
        sprite_ = nullptr;
        shape_ = nullptr;
        target_ = nullptr;
        if (HWND w = std::exchange(hwnd_, nullptr)) DestroyWindow(w);
        try {
            if (comp_) comp_.Close();
        } catch (...) {
        }
        comp_ = nullptr;
    }

    // The thread's end. The queue ends on the thread's own messages, so they are handed
    // on until it has, for a second at most: a queue left half ended keeps its handles
    // for as long as the process runs.
    void Stop() {
        Hide();
        if (!queue_) return;
        try {
            auto ended = queue_.ShutdownQueueAsync();
            ULONGLONG until = GetTickCount64() + 1000;
            while (ended.Status() == wf::AsyncStatus::Started && GetTickCount64() < until) {
                MSG msg;
                if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    DispatchMessageW(&msg);
                } else {
                    MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
                }
            }
        } catch (...) {
        }
        queue_ = nullptr;
    }

private:
    void Make(PCWSTR windowClass, HINSTANCE module, const bloom::Look& look) {
        using winrt::Windows::System::DispatcherQueue;
        if (!queue_ && !DispatcherQueue::GetForCurrentThread()) {
            DispatcherQueueOptions options{sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
            winrt::check_hresult(CreateDispatcherQueueController(options, winrt::put_abi(queue_)));
        }
        comp_ = wuc::Compositor();
        // Let through by the mouse: it lies under the panel, but when the panel is laid out
        // again the panel moves first.
        hwnd_ =
            CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP |
                                WS_EX_LAYERED | WS_EX_TRANSPARENT,
                            windowClass, L"", WS_POPUP | WS_DISABLED, 0, 0, 1, 1, nullptr, nullptr, module, nullptr);
        if (!hwnd_ || !SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA)) {
            winrt::throw_last_error();
        }
        BOOL on = TRUE;
        DwmSetWindowAttribute(hwnd_, DWMWA_TRANSITIONS_FORCEDISABLED, &on, sizeof(on));
        DWM_WINDOW_CORNER_PREFERENCE square = DWMWCP_DONOTROUND;
        DwmSetWindowAttribute(hwnd_, DWMWA_WINDOW_CORNER_PREFERENCE, &square, sizeof(square));
        // A host backdrop brush draws what is behind the window only once the window
        // allows it.
        DwmSetWindowAttribute(hwnd_, 17 /* DWMWA_USE_HOSTBACKDROPBRUSH */, &on, sizeof(on));
        winrt::check_hresult(
            comp_.as<ICompositorDesktopInterop>()->CreateDesktopWindowTarget(hwnd_, TRUE, winrt::put_abi(target_)));
        sprite_ = comp_.CreateSpriteVisual();
        sprite_.Brush(bloom::frost::MakeBrush(comp_, comp_.CreateHostBackdropBrush(), look.frost));
        sprite_.Opacity(look.haze);
        shape_ = comp_.CreateRoundedRectangleGeometry();
        sprite_.Clip(comp_.CreateGeometricClip(shape_));
        target_.Root(sprite_);
    }

    winrt::Windows::System::DispatcherQueueController queue_{nullptr};
    wuc::Compositor comp_{nullptr};
    wuc::Desktop::DesktopWindowTarget target_{nullptr};
    wuc::SpriteVisual sprite_{nullptr};
    wuc::CompositionRoundedRectangleGeometry shape_{nullptr};
    HWND hwnd_ = nullptr;
    bool broken_ = false;
};

}  // namespace sw::glass
