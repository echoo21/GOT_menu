#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <memory>
#include <string>
#include <vector>

// Captures a single top-level window using Windows Graphics Capture (WGC)
// through the raw COM ABI (no C++/WinRT, no Windows SDK headers beyond MinGW).
//
// poll() is non-blocking: it returns true only when a newly arrived frame was
// copied into `bgra` (tightly packed BGRA8, width * height * 4 bytes).
// Start, poll, restart and destroy on the same thread (WinRT apartment owner).
class Capture {
public:
    Capture();
    ~Capture();
    bool start(HWND game);
    bool poll(std::vector<unsigned char>& bgra, int& width, int& height);
    std::string error() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
