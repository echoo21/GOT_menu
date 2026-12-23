#pragma once

#include <memory>
#include <optional>
#include <string>

#include <opencv2/core.hpp>

// A similarity transform (uniform scale + translation, no rotation) from
// reference-frame pixels to the located frame:
//
//     query = scale * reference + (dx, dy)
//
// `scale` is positive.  Pixels use OpenCV's usual continuous coordinates.
struct Match {
    std::string island;
    double scale = 1.0;
    double dx = 0.0;
    double dy = 0.0;
};

// Locates a previously registered map screen inside a same-sized game frame.
//
// Each island owns at most one reference (calling add() again replaces it).
// The reference's `cue` rectangle is a static, screen-fixed map-UI element.
// It is checked independently in every queried frame and excluded from the
// terrain features used to recover the scale/translation.  A result is
// returned only when the cue is present, terrain features agree on a
// spatially spread pose, and the match is not ambiguous.
//
// Only OpenCV core, imgproc and features2d are used.
class Registration {
public:
    Registration();
    ~Registration();
    Registration(Registration&&) noexcept;
    Registration& operator=(Registration&&) noexcept;
    Registration(const Registration&) = delete;
    Registration& operator=(const Registration&) = delete;

    // Registers (or replaces) the reference for `island`.
    // `bgra` is an 8-bit BGRA frame (BGR/gray 8-bit frames are also accepted).
    // `cue` must be a non-empty rectangle fully inside `bgra`.  Invalid calls
    // are ignored, leaving any existing reference for `island` untouched.
    void add(std::string island, const cv::Mat& bgra, cv::Rect cue);

    // Returns the best unambiguous alignment, or std::nullopt when no
    // registered island passes both the cue and terrain checks.
    std::optional<Match> locate(const cv::Mat& bgra);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
