#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <dwmapi.h>

#include <opencv2/core.hpp>

#include <climits>

// Windows Graphics Capture captures a top-level window at its visible DWM
// extended frame bounds, which normally include the title bar and borders.
// The game's client area is inset from those bounds.  clientFrame() returns a
// view of exactly the client area, or an empty cv::Mat when the geometry is
// unavailable, stale, or ambiguous.
//
// Geometry is queried in physical screen pixels using a temporary
// per-monitor-DPI-aware-V2 thread context.  WGC frames are physical pixels too,
// so the captured image is never rescaled or rounded.

namespace client_frame_detail {

// All rectangles are physical screen pixels.  extended_frame is the region
// WGC captures; window_rect is the GetWindowRect fallback; monitor is used to
// recognise client-only fullscreen.
struct WindowGeometry {
    RECT extended_frame{};
    RECT window_rect{};
    RECT client{};
    RECT monitor{};
    bool has_extended_frame = false;
    bool has_window_rect = false;
    bool has_client = false;
    bool has_monitor = false;
};

inline bool validRect(const RECT& r) noexcept {
    return r.right > r.left && r.bottom > r.top;
}

inline bool sameRect(const RECT& a, const RECT& b) noexcept {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}

inline bool frameMatchesRect(const cv::Mat& frame, const RECT& r) noexcept {
    return validRect(r) &&
           static_cast<long long>(r.right) - r.left == frame.cols &&
           static_cast<long long>(r.bottom) - r.top == frame.rows;
}

// Crops client from a frame whose origin and size are bounds.  Empty unless
// the frame matches bounds exactly and client lies fully inside it.
inline cv::Mat cropClient(const cv::Mat& frame, const RECT& bounds, const RECT& client) {
    if (!frameMatchesRect(frame, bounds) || !validRect(client)) return {};

    const long long x = static_cast<long long>(client.left) - bounds.left;
    const long long y = static_cast<long long>(client.top) - bounds.top;
    const long long width = static_cast<long long>(client.right) - client.left;
    const long long height = static_cast<long long>(client.bottom) - client.top;
    if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > frame.cols ||
        y + height > frame.rows) {
        return {};
    }
    return frame(cv::Rect(static_cast<int>(x), static_cast<int>(y), static_cast<int>(width),
                          static_cast<int>(height)));
}

// Pure geometry decision used by clientFrame() and the synthetic tests.
//
// 1. If the client rectangle is the whole monitor and the frame is exactly the
//    client size, treat it as client-only fullscreen and return the whole frame.
// 2. Otherwise crop the client from DWM extended frame bounds (the WGC region).
// 3. If DWM bounds are absent, invalid, or inconsistent with the frame, retry
//    with GetWindowRect.
// 4. If no bounds account for the frame exactly, return empty.
inline cv::Mat clientFrameFromGeometry(const cv::Mat& frame, const WindowGeometry& geometry) {
    if (frame.empty() || frame.dims != 2 || frame.cols <= 0 || frame.rows <= 0) return {};
    if (!geometry.has_client || !validRect(geometry.client)) return {};

    const bool client_only_fullscreen =
        geometry.has_monitor && validRect(geometry.monitor) &&
        sameRect(geometry.client, geometry.monitor);
    if (client_only_fullscreen && frameMatchesRect(frame, geometry.client)) return frame;

    if (geometry.has_extended_frame) {
        cv::Mat roi = cropClient(frame, geometry.extended_frame, geometry.client);
        if (!roi.empty()) return roi;
    }
    if (geometry.has_window_rect) {
        cv::Mat roi = cropClient(frame, geometry.window_rect, geometry.client);
        if (!roi.empty()) return roi;
    }
    return {};
}

// MinGW's default _WIN32_WINNT hides the DPI functions, and this header may be
// included after <windows.h>.  Resolve them dynamically; WGC requires a newer
// Windows, so they exist at runtime.
struct DpiApi {
    using GetThreadContextFn = DPI_AWARENESS_CONTEXT(WINAPI*)();
    using GetAwarenessFn = DPI_AWARENESS(WINAPI*)(DPI_AWARENESS_CONTEXT);
    using SetThreadContextFn = DPI_AWARENESS_CONTEXT(WINAPI*)(DPI_AWARENESS_CONTEXT);

    GetThreadContextFn get_thread_context = nullptr;
    GetAwarenessFn get_awareness = nullptr;
    SetThreadContextFn set_thread_context = nullptr;
};

inline const DpiApi& dpi_api() {
    static const DpiApi api = [] {
        DpiApi result;
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (!user32) user32 = LoadLibraryW(L"user32.dll");
        if (!user32) return result;
        result.get_thread_context = reinterpret_cast<DpiApi::GetThreadContextFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetThreadDpiAwarenessContext")));
        result.get_awareness = reinterpret_cast<DpiApi::GetAwarenessFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "GetAwarenessFromDpiAwarenessContext")));
        result.set_thread_context = reinterpret_cast<DpiApi::SetThreadContextFn>(
            reinterpret_cast<void*>(GetProcAddress(user32, "SetThreadDpiAwarenessContext")));
        return result;
    }();
    return api;
}

// Temporarily guarantees physical-pixel Win32 geometry queries on this thread.
// Restores the previous context on exit.  If the thread is already per-monitor
// aware, nothing is changed.  ready() is false if physical coordinates cannot
// be guaranteed.
class PhysicalDpiScope {
public:
    PhysicalDpiScope() noexcept {
        const DpiApi& api = dpi_api();
        if (!api.get_thread_context || !api.get_awareness || !api.set_thread_context) return;

        const DPI_AWARENESS_CONTEXT current = api.get_thread_context();
        if (current && api.get_awareness(current) == DPI_AWARENESS_PER_MONITOR_AWARE) {
            ready_ = true;
            return;
        }

        const DPI_AWARENESS_CONTEXT previous =
            api.set_thread_context(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        if (!previous) return;
        previous_ = previous;
        changed_ = true;
        ready_ = true;
    }

    ~PhysicalDpiScope() noexcept {
        if (!changed_) return;
        const DpiApi& api = dpi_api();
        if (api.set_thread_context) api.set_thread_context(previous_);
    }

    PhysicalDpiScope(const PhysicalDpiScope&) = delete;
    PhysicalDpiScope& operator=(const PhysicalDpiScope&) = delete;

    bool ready() const noexcept { return ready_; }

private:
    DPI_AWARENESS_CONTEXT previous_ = nullptr;
    bool changed_ = false;
    bool ready_ = false;
};

// Queries client, DWM extended frame, GetWindowRect fallback and monitor
// rectangles, all in physical pixels.
inline bool readWindowGeometry(HWND game, WindowGeometry& geometry) noexcept {
    geometry = WindowGeometry{};
    if (!game || !IsWindow(game) || IsIconic(game)) return false;

    PhysicalDpiScope dpi;
    if (!dpi.ready()) return false;

    RECT client{};
    if (!GetClientRect(game, &client) || !validRect(client)) return false;
    POINT origin{0, 0};
    if (!ClientToScreen(game, &origin)) return false;

    const long long width = static_cast<long long>(client.right) - client.left;
    const long long height = static_cast<long long>(client.bottom) - client.top;
    const long long right = static_cast<long long>(origin.x) + width;
    const long long bottom = static_cast<long long>(origin.y) + height;
    if (width <= 0 || height <= 0 || right > LONG_MAX || bottom > LONG_MAX) return false;
    geometry.client = RECT{origin.x, origin.y, static_cast<LONG>(right), static_cast<LONG>(bottom)};
    geometry.has_client = true;

    RECT extended{};
    if (SUCCEEDED(DwmGetWindowAttribute(game, DWMWA_EXTENDED_FRAME_BOUNDS, &extended,
                                        sizeof(extended))) &&
        validRect(extended)) {
        geometry.extended_frame = extended;
        geometry.has_extended_frame = true;
    }

    RECT window{};
    if (GetWindowRect(game, &window) && validRect(window)) {
        geometry.window_rect = window;
        geometry.has_window_rect = true;
    }

    HMONITOR monitor = MonitorFromWindow(game, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (monitor && GetMonitorInfoW(monitor, &info) && validRect(info.rcMonitor)) {
        geometry.monitor = info.rcMonitor;
        geometry.has_monitor = true;
    }
    return true;
}

}  // namespace client_frame_detail

// Returns a view of exactly the client area of game inside a WGC frame, or an
// empty cv::Mat if the geometry is unavailable, stale, or ambiguous.
inline cv::Mat clientFrame(HWND game, const cv::Mat& frame) {
    client_frame_detail::WindowGeometry geometry;
    if (!client_frame_detail::readWindowGeometry(game, geometry)) return {};
    return client_frame_detail::clientFrameFromGeometry(frame, geometry);
}
