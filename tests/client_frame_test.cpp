// Synthetic geometry tests for client_frame.h.  Own main, no test framework.
// No real game window or capture is used: geometry is supplied directly and
// frames encode their own coordinates so crops and strides can be checked.

#include "client_frame.h"

#include <opencv2/core.hpp>

#include <cstdint>
#include <iostream>
#include <string>

namespace {

using client_frame_detail::WindowGeometry;

int g_failures = 0;

void check(bool condition, const std::string& name, const std::string& detail = {}) {
    if (!condition) ++g_failures;
    std::cout << (condition ? "[ PASS ] " : "[ FAIL ] ") << name
              << (detail.empty() ? "" : " - " + detail) << '\n';
}

RECT rect(long left, long top, long right, long bottom) {
    return RECT{left, top, right, bottom};
}

WindowGeometry geometry(RECT monitor, RECT client, RECT extended, RECT window) {
    WindowGeometry g;
    g.monitor = monitor;
    g.has_monitor = true;
    g.client = client;
    g.has_client = true;
    g.extended_frame = extended;
    g.has_extended_frame = true;
    g.window_rect = window;
    g.has_window_rect = true;
    return g;
}

// Every pixel uniquely identifies its (x, y) position in the frame.
cv::Mat makeFrame(int width, int height) {
    cv::Mat frame(height, width, CV_8UC4);
    for (int y = 0; y < height; ++y) {
        cv::Vec4b* row = frame.ptr<cv::Vec4b>(y);
        for (int x = 0; x < width; ++x) {
            row[x] = cv::Vec4b(static_cast<unsigned char>(x & 0xFF),
                               static_cast<unsigned char>((x >> 8) & 0xFF),
                               static_cast<unsigned char>(y & 0xFF),
                               static_cast<unsigned char>((y >> 8) & 0xFF));
        }
    }
    return frame;
}

std::string sizeText(const cv::Mat& m) {
    return std::to_string(m.cols) + "x" + std::to_string(m.rows);
}

void expectRoi(const std::string& name, const cv::Mat& frame, const cv::Mat& roi, int x, int y,
               int width, int height) {
    bool ok = !roi.empty() && roi.cols == width && roi.rows == height && roi.type() == frame.type();
    std::string detail;
    if (!ok) {
        detail = "got " + sizeText(roi) + ", expected " + std::to_string(width) + "x" +
                 std::to_string(height);
    } else {
        const auto offset = static_cast<std::ptrdiff_t>(y) * static_cast<std::ptrdiff_t>(frame.step) +
                            static_cast<std::ptrdiff_t>(x) * static_cast<std::ptrdiff_t>(frame.elemSize());
        if (roi.data != frame.data + offset || roi.step != frame.step) {
            ok = false;
            detail = "ROI is not a view at the expected offset/stride";
        }
        for (int yy = 0; yy < height && ok; ++yy) {
            const cv::Vec4b* src = frame.ptr<cv::Vec4b>(y + yy) + x;
            const cv::Vec4b* dst = roi.ptr<cv::Vec4b>(yy);
            for (int xx = 0; xx < width; ++xx) {
                if (src[xx] != dst[xx]) {
                    ok = false;
                    detail = "pixel mismatch at (" + std::to_string(x + xx) + "," +
                             std::to_string(y + yy) + ")";
                    break;
                }
            }
        }
    }
    check(ok, name, detail);
}

void expectEmpty(const std::string& name, const cv::Mat& roi, const std::string& detail = {}) {
    check(roi.empty(), name, roi.empty() ? detail : "got " + sizeText(roi));
}

void testDwmWindowed() {
    const cv::Mat frame = makeFrame(800, 600);

    // GetWindowRect includes invisible resize borders; WGC and DWM use the
    // visible extended frame, so the window rect must not be used here.
    WindowGeometry g = geometry(rect(0, 0, 2560, 1440), rect(108, 81, 892, 600),
                                rect(100, 50, 900, 650), rect(93, 43, 907, 657));
    expectRoi("windowed: crop client from DWM extended frame", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);

    // Both rectangles match the frame size but have different origins.  DWM wins.
    g = geometry(rect(0, 0, 2560, 1440), rect(108, 81, 892, 600), rect(100, 50, 900, 650),
                 rect(90, 40, 890, 640));
    expectRoi("windowed: DWM bounds preferred over matching window rect", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);

    // Borderless/popup window with no non-client area.
    const cv::Mat popup = makeFrame(784, 519);
    g = geometry(rect(0, 0, 1920, 1080), rect(100, 50, 884, 569), rect(100, 50, 884, 569),
                 rect(100, 50, 884, 569));
    expectRoi("windowed: client equals extended frame", popup,
              client_frame_detail::clientFrameFromGeometry(popup, g), 0, 0, 784, 519);

    // Client may touch the right and bottom edges exactly.
    g = geometry(rect(0, 0, 1920, 1080), rect(116, 81, 900, 650), rect(100, 50, 900, 650),
                 rect(100, 50, 900, 650));
    expectRoi("windowed: client touches bounds exactly", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 16, 31, 784, 569);

    // Secondary monitor to the left/top of the primary: negative coordinates.
    g = geometry(rect(-1920, -1080, 0, 0), rect(-992, -469, -208, 50),
                 rect(-1000, -500, -200, 100), rect(-1000, -500, -200, 100));
    expectRoi("windowed: negative screen coordinates", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);
}

void testWindowRectFallback() {
    const cv::Mat frame = makeFrame(800, 600);
    const RECT monitor = rect(0, 0, 1920, 1080);
    const RECT client = rect(308, 231, 1092, 750);
    const RECT window = rect(300, 200, 1100, 800);

    WindowGeometry g = geometry(monitor, client, rect(0, 0, 10, 10), window);
    g.has_extended_frame = false;
    expectRoi("fallback: GetWindowRect when DWM unavailable", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);

    // DWM bounds are stale and do not match the frame; fall back to GetWindowRect.
    g = geometry(monitor, client, rect(100, 50, 920, 670), window);
    expectRoi("fallback: GetWindowRect when DWM size mismatches frame", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);

    // DWM matches the frame size but does not contain the client; fallback works.
    g = geometry(monitor, rect(125, 81, 909, 600), rect(100, 50, 900, 650),
                 rect(120, 50, 920, 650));
    expectRoi("fallback: GetWindowRect when DWM excludes client", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 5, 31, 784, 519);

    // Invalid DWM rectangle is ignored.
    g = geometry(monitor, client, rect(900, 50, 100, 650), window);
    expectRoi("fallback: invalid DWM rect ignored", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 8, 31, 784, 519);

    g = geometry(monitor, client, rect(100, 50, 900, 650), window);
    g.has_extended_frame = false;
    g.has_window_rect = false;
    expectEmpty("uncertain: neither DWM nor GetWindowRect available",
                client_frame_detail::clientFrameFromGeometry(frame, g));

    g = geometry(monitor, client, rect(100, 50, 900, 650), rect(93, 43, 907, 657));
    expectEmpty("uncertain: frame matches neither DWM nor window rect",
                client_frame_detail::clientFrameFromGeometry(makeFrame(816, 616), g));
}

void testPerMonitorDpi() {
    // 150% scale: physical client is 2400x1350; frame and bounds are physical.
    WindowGeometry g = geometry(rect(0, 0, 3840, 2160), rect(640, 380, 3040, 1730),
                                rect(600, 300, 3040, 1750), rect(590, 290, 3050, 1760));
    const cv::Mat frame = makeFrame(2440, 1450);
    expectRoi("DPI 150%: physical client ROI", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 40, 80, 2400, 1350);

    // A logical-size frame is not silently scaled.
    expectEmpty("DPI 150%: logical-size frame rejected",
                client_frame_detail::clientFrameFromGeometry(makeFrame(1600, 900), g));
    expectEmpty("windowed: client-size frame rejected without fullscreen",
                client_frame_detail::clientFrameFromGeometry(makeFrame(2400, 1350), g));

    // 200% scale on a secondary monitor with negative coordinates.
    g = geometry(rect(-2560, 0, 0, 1440), rect(-2544, 48, -656, 984),
                 rect(-2560, 0, -640, 1000), rect(-2568, -8, -632, 1008));
    const cv::Mat frame200 = makeFrame(1920, 1000);
    expectRoi("DPI 200%: secondary monitor physical ROI", frame200,
              client_frame_detail::clientFrameFromGeometry(frame200, g), 16, 48, 1888, 936);
}

void testFullscreen() {
    WindowGeometry g = geometry(rect(0, 0, 2560, 1440), rect(0, 0, 2560, 1440),
                                rect(0, 0, 2560, 1440), rect(0, 0, 2560, 1440));
    cv::Mat frame = makeFrame(2560, 1440);
    expectRoi("fullscreen: borderless frame returned whole", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 0, 0, 2560, 1440);

    g = geometry(rect(-1920, 0, 0, 1080), rect(-1920, 0, 0, 1080), rect(-1920, 0, 0, 1080),
                 rect(-1920, 0, 0, 1080));
    frame = makeFrame(1920, 1080);
    expectRoi("fullscreen: secondary monitor borderless", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 0, 0, 1920, 1080);

    // Client-only fullscreen: stale/irrelevant non-client bounds must not cause
    // a crop or a false empty result when the frame is the whole client.
    const RECT monitor = rect(0, 0, 2560, 1440);
    g = geometry(monitor, monitor, rect(100, 100, 2400, 1300), rect(8, 31, 2552, 1432));
    frame = makeFrame(2560, 1440);
    expectRoi("fullscreen: client-only frame ignores stale bounds", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 0, 0, 2560, 1440);

    g = geometry(monitor, monitor, rect(0, 0, 0, 0), rect(0, 0, 0, 0));
    g.has_extended_frame = false;
    g.has_window_rect = false;
    expectRoi("fullscreen: client-only frame without bounds", frame,
              client_frame_detail::clientFrameFromGeometry(frame, g), 0, 0, 2560, 1440);

    // A stale DWM-sized frame cannot be cropped to a larger client.
    g = geometry(monitor, monitor, rect(100, 100, 2400, 1300), rect(8, 31, 2552, 1432));
    expectEmpty("fullscreen: stale smaller frame rejected",
                client_frame_detail::clientFrameFromGeometry(makeFrame(2300, 1200), g));
    expectEmpty("fullscreen: off-by-one frame rejected",
                client_frame_detail::clientFrameFromGeometry(makeFrame(2559, 1440), g));
}

void testUncertainAndViews() {
    const RECT monitor = rect(0, 0, 1920, 1080);
    const RECT client = rect(108, 81, 892, 600);
    const RECT extended = rect(100, 50, 900, 650);
    const cv::Mat frame = makeFrame(800, 600);
    WindowGeometry g = geometry(monitor, client, extended, extended);

    expectEmpty("invalid: empty frame",
                client_frame_detail::clientFrameFromGeometry(cv::Mat{}, g));
    expectEmpty("invalid: frame width off by one",
                client_frame_detail::clientFrameFromGeometry(makeFrame(799, 600), g));
    expectEmpty("invalid: frame height off by one",
                client_frame_detail::clientFrameFromGeometry(makeFrame(800, 599), g));

    g.has_client = false;
    expectEmpty("invalid: missing client geometry",
                client_frame_detail::clientFrameFromGeometry(frame, g));

    g = geometry(monitor, rect(108, 81, 108, 600), extended, extended);
    expectEmpty("invalid: zero-width client",
                client_frame_detail::clientFrameFromGeometry(frame, g));

    g = geometry(monitor, rect(120, 81, 910, 600), extended, extended);
    g.has_window_rect = false;
    expectEmpty("invalid: client extends past frame bounds",
                client_frame_detail::clientFrameFromGeometry(frame, g));

    // Client equals the frame size but not the monitor, and bounds do not match.
    g = geometry(monitor, rect(0, 0, 2560, 1440), rect(100, 100, 2400, 1300),
                 rect(100, 100, 2400, 1300));
    g.has_monitor = false;
    expectEmpty("invalid: fullscreen shortcut requires monitor",
                client_frame_detail::clientFrameFromGeometry(makeFrame(2560, 1440), g));

    // A non-contiguous frame view must still crop relative to its own origin.
    const cv::Mat big = makeFrame(1000, 700);
    const cv::Mat sub = big(cv::Rect(50, 40, 800, 600));
    g = geometry(monitor, client, extended, extended);
    expectRoi("view: non-contiguous frame keeps parent stride", sub,
              client_frame_detail::clientFrameFromGeometry(sub, g), 8, 31, 784, 519);

    // Public entry point rejects invalid handles without touching capture.
    const cv::Mat small = makeFrame(64, 48);
    expectEmpty("public: null HWND", clientFrame(nullptr, small));
    expectEmpty("public: invalid HWND",
                clientFrame(reinterpret_cast<HWND>(static_cast<std::uintptr_t>(1)), small));
    expectEmpty("public: null HWND and empty frame", clientFrame(nullptr, cv::Mat{}));
}

}  // namespace

int main() {
    testDwmWindowed();
    testWindowRectFallback();
    testPerMonitorDpi();
    testFullscreen();
    testUncertainAndViews();

    if (g_failures) {
        std::cout << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "all client_frame checks passed\n";
    return 0;
}
