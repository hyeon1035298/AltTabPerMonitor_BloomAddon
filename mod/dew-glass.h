// SPDX-License-Identifier: GPL-3.0-only
//
// Alt+Tab per monitor: the glass under the switcher's panel in Bloom's 이슬 (Dew) style.
// What is behind the panel, blurred by Windows (the host backdrop), has its colors
// deepened and a gray's luminosity mixed in, as Bloom's own 이슬 windows have theirs
// (Native/GlassEffect.cs): a bright window behind a dark panel comes out dark while its
// color still shows. The panel is drawn over it see-through. The glass is a composition
// visual in a window of its own right under the panel's, since composition draws over a
// window's own pixels and never under them.
//
// The effect is written in Direct2D's terms: composition asks each effect its CLSID, its
// properties by Direct2D's index and its sources, and runs it itself.

#pragma once

#include <windows.h>

#include <dwmapi.h>

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Effects.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/base.h>

// CoreMessaging's CreateDispatcherQueueController, declared here: <dispatcherqueue.h>
// brings in windows.system.h, which llvm-mingw's headers fail to compile.
enum DISPATCHERQUEUE_THREAD_APARTMENTTYPE { DQTAT_COM_NONE = 0, DQTAT_COM_ASTA = 1, DQTAT_COM_STA = 2 };
enum DISPATCHERQUEUE_THREAD_TYPE { DQTYPE_THREAD_DEDICATED = 1, DQTYPE_THREAD_CURRENT = 2 };
struct DispatcherQueueOptions {
    DWORD dwSize;
    DISPATCHERQUEUE_THREAD_TYPE threadType;
    DISPATCHERQUEUE_THREAD_APARTMENTTYPE apartmentType;
};
extern "C" HRESULT WINAPI CreateDispatcherQueueController(DispatcherQueueOptions options,
                                                          void** controller);

namespace sw::glass {

// windows.ui.composition.interop.h and windows.graphics.effects.interop.h (the Windows
// SDK's; llvm-mingw has neither). The mapping argument is an int-sized enum.
#undef INTERFACE
#define INTERFACE ICompositorDesktopInterop
DECLARE_INTERFACE_IID_(ICompositorDesktopInterop, IUnknown, "29E691FA-4567-4DCA-B319-D0F207EB6807") {
    STDMETHOD(CreateDesktopWindowTarget)(HWND hwnd, BOOL isTopmost, void** result) PURE;
    STDMETHOD(EnsureOnThread)(DWORD threadId) PURE;
};
#undef INTERFACE
#define INTERFACE IGraphicsEffectD2D1Interop
DECLARE_INTERFACE_IID_(IGraphicsEffectD2D1Interop, IUnknown, "2FC57384-A068-44D7-A331-30982FCF7177") {
    STDMETHOD(GetEffectId)(GUID * id) PURE;
    STDMETHOD(GetNamedPropertyMapping)(LPCWSTR name, UINT * index, int* mapping) PURE;
    STDMETHOD(GetPropertyCount)(UINT * count) PURE;
    STDMETHOD(GetProperty)(UINT index, void** value) PURE;  // ABI IPropertyValue
    STDMETHOD(GetSource)(UINT index, void** source) PURE;   // ABI IGraphicsEffectSource
    STDMETHOD(GetSourceCount)(UINT * count) PURE;
};
#undef INTERFACE

}  // namespace sw::glass

template <>
inline constexpr winrt::guid winrt::impl::guid_v<sw::glass::ICompositorDesktopInterop>{
    0x29E691FA, 0x4567, 0x4DCA, {0xB3, 0x19, 0xD0, 0xF2, 0x07, 0xEB, 0x68, 0x07}};
template <>
inline constexpr winrt::guid winrt::impl::guid_v<sw::glass::IGraphicsEffectD2D1Interop>{
    0x2FC57384, 0xA068, 0x44D7, {0xA3, 0x31, 0x30, 0x98, 0x2F, 0xCF, 0x71, 0x77}};

namespace sw::glass {

namespace wf = winrt::Windows::Foundation;
namespace wge = winrt::Windows::Graphics::Effects;
namespace wuc = winrt::Windows::UI::Composition;

// d2d1effects.h's CLSIDs, written out so that nothing has to define them.
constexpr GUID kBlend{0x81c5b77b, 0x13f8, 0x4cdd, {0xad, 0x20, 0xc8, 0x90, 0x54, 0x7a, 0xc6, 0x5d}};
constexpr GUID kFlood{0x61c23c20, 0xae69, 0x4d8e, {0x94, 0xcf, 0x50, 0x07, 0x8d, 0xf6, 0x38, 0xf2}};
constexpr GUID kColorMatrix{
    0x921f03d6, 0x641c, 0x47df, {0x85, 0x2d, 0xb4, 0xbb, 0x61, 0x53, 0xae, 0x11}};
// The foreground's luminosity with the background's hue and saturation. Direct2D calls
// that 23 (D2D1_BLEND_MODE_LUMINOSITY), but composition has 22 and 23 the other way round.
constexpr uint32_t kLuminosity = 22;

// One effect: its CLSID, its properties in Direct2D's order and its inputs (Blend: 0 the
// background, 1 the foreground).
struct Effect : winrt::implements<Effect, wge::IGraphicsEffect, wge::IGraphicsEffectSource,
                                  IGraphicsEffectD2D1Interop> {
    Effect(const GUID& id, std::vector<wf::IPropertyValue> props,
           std::vector<wge::IGraphicsEffectSource> sources)
        : id_(id), props_(std::move(props)), sources_(std::move(sources)) {}

    winrt::hstring Name() const { return name_; }
    void Name(const winrt::hstring& name) { name_ = name; }

    STDMETHODIMP GetEffectId(GUID* id) noexcept override {
        if (!id) return E_POINTER;
        *id = id_;
        return S_OK;
    }
    // No property is named: nothing here is animated.
    STDMETHODIMP GetNamedPropertyMapping(LPCWSTR, UINT*, int*) noexcept override {
        return E_INVALIDARG;
    }
    STDMETHODIMP GetPropertyCount(UINT* count) noexcept override {
        if (!count) return E_POINTER;
        *count = static_cast<UINT>(props_.size());
        return S_OK;
    }
    STDMETHODIMP GetProperty(UINT index, void** value) noexcept override {
        if (!value) return E_POINTER;
        if (index >= props_.size()) return E_INVALIDARG;
        wf::IPropertyValue copy = props_[index];
        *value = winrt::detach_abi(copy);
        return S_OK;
    }
    STDMETHODIMP GetSource(UINT index, void** source) noexcept override {
        if (!source) return E_POINTER;
        if (index >= sources_.size()) return E_INVALIDARG;
        wge::IGraphicsEffectSource copy = sources_[index];
        *source = winrt::detach_abi(copy);
        return S_OK;
    }
    STDMETHODIMP GetSourceCount(UINT* count) noexcept override {
        if (!count) return E_POINTER;
        *count = static_cast<UINT>(sources_.size());
        return S_OK;
    }

   private:
    GUID id_;
    winrt::hstring name_;
    std::vector<wf::IPropertyValue> props_;
    std::vector<wge::IGraphicsEffectSource> sources_;
};

// 이슬's frost, as Bloom's own windows have it: the gray whose luminosity goes in (near
// the panel's own ground), how much of it by Bloom's 유리 투명도 (`see`, 15 to 75: 0.45
// at 30, 0.30 at 75, so a higher setting lets more of what is behind through), and how far
// the color behind is saturated first, so that what comes through stays color.
constexpr uint32_t kDarkGray = 0x1E1E20, kLightGray = 0xFCFCFC;
constexpr float kSaturation = 1.6f;
inline float Amount(int see) {
    return std::clamp(0.45f - (see - 30) * (0.15f / 45.0f), 0.30f, 0.55f);
}

// Direct2D's 5 x 4 color matrix (a row per input R, G, B, A and the offset) that saturates
// by `s` round each pixel's luminance (Rec. 709 weights), alpha kept.
inline std::vector<float> Saturate(float s) {
    float r = 0.2126f * (1 - s), g = 0.7152f * (1 - s), b = 0.0722f * (1 - s);
    return {r + s, r, r, 0, g, g + s, g, 0, b, b, b + s, 0, 0, 0, 0, 1, 0, 0, 0, 0};
}

// The glass's brush: `backdrop` saturated, with the theme's gray's luminosity mixed in.
// Throws when composition cannot make the effect.
inline wuc::CompositionBrush Frost(const wuc::Compositor& comp,
                                   const wuc::CompositionBrush& backdrop, bool dark, int see) {
    uint32_t gray = dark ? kDarkGray : kLightGray;
    auto channel = [&](int shift) { return ((gray >> shift) & 0xFF) / 255.0f; };
    float color[4] = {channel(16), channel(8), channel(0), Amount(see)};  // straight alpha
    auto flood = winrt::make<Effect>(
        kFlood,
        std::vector<wf::IPropertyValue>{
            wf::PropertyValue::CreateSingleArray(color).as<wf::IPropertyValue>()},
        std::vector<wge::IGraphicsEffectSource>{});
    // Every property in Direct2D's order (the matrix, the alpha mode, clamped output):
    // composition takes no fewer.
    std::vector<float> matrix = Saturate(kSaturation);
    auto saturated = winrt::make<Effect>(
        kColorMatrix,
        std::vector<wf::IPropertyValue>{
            wf::PropertyValue::CreateSingleArray(matrix).as<wf::IPropertyValue>(),
            wf::PropertyValue::CreateUInt32(1 /* D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED */)
                .as<wf::IPropertyValue>(),
            wf::PropertyValue::CreateBoolean(true).as<wf::IPropertyValue>()},
        std::vector<wge::IGraphicsEffectSource>{
            wuc::CompositionEffectSourceParameter(L"Backdrop")});
    auto blend = winrt::make<Effect>(
        kBlend,
        std::vector<wf::IPropertyValue>{
            wf::PropertyValue::CreateUInt32(kLuminosity).as<wf::IPropertyValue>()},
        std::vector<wge::IGraphicsEffectSource>{saturated.as<wge::IGraphicsEffectSource>(),
                                                flood.as<wge::IGraphicsEffectSource>()});
    auto factory = comp.CreateEffectFactory(blend);
    auto status = factory.LoadStatus();
    if (status != wuc::CompositionEffectFactoryLoadStatus::Success &&
        status != wuc::CompositionEffectFactoryLoadStatus::Pending) {
        HRESULT why = factory.ExtendedError();
        winrt::throw_hresult(FAILED(why) ? why : E_FAIL);
    }
    auto brush = factory.CreateBrush();
    brush.SetSourceParameter(L"Backdrop", backdrop);
    return brush;
}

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
    bool Show(HWND panel, PCWSTR windowClass, HINSTANCE module, UINT taken, float radius,
              bool dark, int see) {
        if (broken_) return false;
        try {
            RECT at{};
            GetWindowRect(panel, &at);
            float w = static_cast<float>(at.right - at.left);
            float h = static_cast<float>(at.bottom - at.top);
            bool made = !hwnd_;
            if (made) Make(windowClass, module, dark, see);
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
            Wh_Log(L"no dew glass (0x%08X): the panel stays solid",
                   static_cast<unsigned>(winrt::to_hresult()));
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
    void Make(PCWSTR windowClass, HINSTANCE module, bool dark, int see) {
        using winrt::Windows::System::DispatcherQueue;
        if (!queue_ && !DispatcherQueue::GetForCurrentThread()) {
            DispatcherQueueOptions options{sizeof(options), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE};
            winrt::check_hresult(CreateDispatcherQueueController(options, winrt::put_abi(queue_)));
        }
        comp_ = wuc::Compositor();
        // Let through by the mouse: it lies under the panel, but when the panel is laid out
        // again the panel moves first.
        hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE |
                                    WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TRANSPARENT,
                                windowClass, L"", WS_POPUP | WS_DISABLED, 0, 0, 1, 1, nullptr,
                                nullptr, module, nullptr);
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
        winrt::check_hresult(comp_.as<ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd_, TRUE, winrt::put_abi(target_)));
        sprite_ = comp_.CreateSpriteVisual();
        sprite_.Brush(Frost(comp_, comp_.CreateHostBackdropBrush(), dark, see));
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
