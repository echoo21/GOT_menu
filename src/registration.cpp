#include "registration.h"

#include <opencv2/features2d.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <utility>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Tunables
// ---------------------------------------------------------------------------

// Feature extraction works on a downscaled copy when the frame is large.
// Scale is unchanged by this (both frames use the same factor); translation
// is converted back to original pixels.
constexpr int kMaxWorkDim = 720;
constexpr int kMaxFeatures = 1200;
constexpr float kSiftContrast = 0.025f;

constexpr int kMinInliers = 12;
constexpr double kMinScale = 0.25;
constexpr double kMaxScale = 4.0;
constexpr double kRatioTest = 0.78;
constexpr float kMaxDescriptorDistance = 380.0f;

constexpr double kRansacThreshold = 3.0; // working pixels
constexpr double kMinPairBaseline = 12.0; // working pixels
constexpr int kHypothesisCount = 4000;
constexpr int kMaxRawModes = 32;
constexpr int kRefineModes = 12;
constexpr int kMaxValidModes = 12;

// Cue (static screen-fixed map UI) checks.
constexpr int kCueMarginWork = 6; // excluded around the cue in terrain features
constexpr int kCueTileSize = 16;
constexpr double kCueMinStd = 2.0; // below this a cue is treated as flat colour
constexpr double kCueTileMinStd = 2.5;
constexpr double kCueGrayNcc = 0.78;
constexpr double kCueColorNcc = 0.65;
constexpr double kCueTileNcc = 0.60;
constexpr double kCueTileFrac = 0.65;
constexpr double kCueGrayResidualTol = 12.0;
constexpr double kCueColorResidualTol = 16.0;
constexpr double kCueMinGrayGood = 0.85;
constexpr double kCueMinColorGood = 0.84;
constexpr double kCueMinGradAgree = 0.95;
constexpr double kFlatMeanTol = 10.0;
constexpr double kFlatMaeTol = 12.0;

// Spatial coverage (grid is relative to the visible overlap region).
constexpr int kCoverageGrid = 4;
constexpr int kMinCoverageCells = 4;
constexpr double kMaxCellShare = 0.60;
constexpr double kMinBboxFrac = 0.35;
constexpr double kMinHullFrac = 0.05;
constexpr double kMinOverlapFrac = 0.03;

// Dense terrain consistency check after RANSAC.
constexpr double kPhotoGrayNcc = 0.35;
constexpr double kPhotoGradAgree = 0.35;
constexpr double kPhotoTileNcc = 0.45;
constexpr double kPhotoTileFrac = 0.55;
constexpr int kPhotoMinTexturedTiles = 4;
constexpr int kPhotoTileGrid = 4;
constexpr int kPhotoMinValidPixels = 256;

// Ambiguity: a distinct runner-up that is nearly as strong rejects the frame.
constexpr double kAmbiguityCountRatio = 0.75;
constexpr double kAmbiguityQualityRatio = 0.80;

constexpr double kMinModelDistinctScale = 0.035;

// ---------------------------------------------------------------------------
// Small image helpers
// ---------------------------------------------------------------------------

bool toGrayAndBgr(const cv::Mat& src, cv::Mat& gray, cv::Mat& bgr) {
    if (src.empty() || src.depth() != CV_8U) return false;
    switch (src.channels()) {
        case 4:
            cv::cvtColor(src, gray, cv::COLOR_BGRA2GRAY);
            cv::cvtColor(src, bgr, cv::COLOR_BGRA2BGR);
            break;
        case 3:
            cv::cvtColor(src, gray, cv::COLOR_BGR2GRAY);
            bgr = src.clone();
            break;
        case 1:
            gray = src.clone();
            cv::cvtColor(src, bgr, cv::COLOR_GRAY2BGR);
            break;
        default:
            return false;
    }
    return !gray.empty() && !bgr.empty() && gray.size() == bgr.size();
}

cv::Mat resizeGray(const cv::Mat& gray, int w, int h) {
    if (gray.cols == w && gray.rows == h) return gray.clone();
    cv::Mat out;
    const int interp = (w < gray.cols || h < gray.rows) ? cv::INTER_AREA : cv::INTER_LINEAR;
    cv::resize(gray, out, cv::Size(w, h), 0.0, 0.0, interp);
    return out;
}

cv::Rect cueWorkRect(const cv::Rect& cue, double sx, double sy, int w, int h) {
    const int x0 = static_cast<int>(std::floor(cue.x * sx)) - kCueMarginWork;
    const int y0 = static_cast<int>(std::floor(cue.y * sy)) - kCueMarginWork;
    const int x1 = static_cast<int>(std::ceil((cue.x + cue.width) * sx)) + kCueMarginWork;
    const int y1 = static_cast<int>(std::ceil((cue.y + cue.height) * sy)) + kCueMarginWork;
    const cv::Rect r(x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0));
    return r & cv::Rect(0, 0, w, h);
}

cv::Mat makeTerrainMask(cv::Size size, const cv::Rect& excluded) {
    cv::Mat mask(size, CV_8U, cv::Scalar(255));
    constexpr int border = 2;
    if (size.width > 2 * border && size.height > 2 * border) {
        mask.rowRange(0, border).setTo(0);
        mask.rowRange(size.height - border, size.height).setTo(0);
        mask.colRange(0, border).setTo(0);
        mask.colRange(size.width - border, size.width).setTo(0);
    }
    const cv::Rect r = excluded & cv::Rect(0, 0, size.width, size.height);
    if (r.width > 0 && r.height > 0) mask(r).setTo(0);
    return mask;
}

bool insideRect(const cv::Point2f& p, const cv::Rect& r) {
    return r.width > 0 && r.height > 0 && p.x >= r.x && p.y >= r.y &&
           p.x < r.x + r.width && p.y < r.y + r.height;
}

// Pearson correlation of two single-channel 8-bit images.  Returns -1 when a
// correlation is undefined (flat patch or mismatched sizes).
double pearsonU8(const cv::Mat& a, const cv::Mat& b) {
    if (a.empty() || b.empty() || a.size() != b.size() || a.type() != CV_8U || b.type() != CV_8U)
        return -1.0;
    double sa = 0.0, sb = 0.0, saa = 0.0, sbb = 0.0, sab = 0.0;
    std::size_t n = 0;
    for (int y = 0; y < a.rows; ++y) {
        const uchar* pa = a.ptr<uchar>(y);
        const uchar* pb = b.ptr<uchar>(y);
        for (int x = 0; x < a.cols; ++x) {
            const double va = pa[x];
            const double vb = pb[x];
            sa += va;
            sb += vb;
            saa += va * va;
            sbb += vb * vb;
            sab += va * vb;
            ++n;
        }
    }
    if (n < 2) return -1.0;
    const double ma = sa / n;
    const double mb = sb / n;
    const double vara = saa / n - ma * ma;
    const double varb = sbb / n - mb * mb;
    const double cov = sab / n - ma * mb;
    if (vara < 1e-6 || varb < 1e-6) return -1.0;
    return cov / std::sqrt(vara * varb);
}

double meanAbsDiffAffineU8(const cv::Mat& a, const cv::Mat& b, double gain, double bias) {
    if (a.empty() || b.empty() || a.size() != b.size() || a.type() != b.type()) return 255.0;
    double sum = 0.0;
    std::size_t n = 0;
    for (int y = 0; y < a.rows; ++y) {
        const uchar* pa = a.ptr<uchar>(y);
        const uchar* pb = b.ptr<uchar>(y);
        const int bytes = a.cols * a.channels();
        for (int x = 0; x < bytes; ++x) {
            sum += std::abs(static_cast<double>(pb[x]) - (gain * pa[x] + bias));
            ++n;
        }
    }
    return n == 0 ? 255.0 : sum / n;
}

// ---------------------------------------------------------------------------
// Cue handling
// ---------------------------------------------------------------------------

struct CueTemplate {
    cv::Rect rect;
    cv::Mat gray;
    cv::Mat bgr;
    std::array<cv::Mat, 3> channels;
    std::array<double, 3> channelStd{};
    std::array<double, 3> channelMean{};
    std::vector<cv::Rect> texturedTiles;
    double grayStd = 0.0;
    bool textured = false;
};

struct CueResult {
    bool ok = false;
    double score = 0.0;
    double grayNcc = 0.0;
    double colorNcc = 0.0;
    double tileFrac = 0.0;
};

CueTemplate makeCueTemplate(const cv::Mat& gray, const cv::Mat& bgr, const cv::Rect& rect) {
    CueTemplate t;
    t.rect = rect;
    gray(rect).copyTo(t.gray);
    bgr(rect).copyTo(t.bgr);

    cv::Scalar mean, stddev;
    cv::meanStdDev(t.gray, mean, stddev);
    t.grayStd = stddev[0];
    t.textured = t.grayStd >= kCueMinStd;

    std::vector<cv::Mat> ch;
    cv::split(t.bgr, ch);
    for (int c = 0; c < 3; ++c) {
        t.channels[c] = ch[c];
        cv::meanStdDev(t.channels[c], mean, stddev);
        t.channelMean[c] = mean[0];
        t.channelStd[c] = stddev[0];
    }

    if (t.textured) {
        for (int y = 0; y < t.gray.rows; y += kCueTileSize) {
            for (int x = 0; x < t.gray.cols; x += kCueTileSize) {
                const cv::Rect tile(x, y, std::min(kCueTileSize, t.gray.cols - x),
                                    std::min(kCueTileSize, t.gray.rows - y));
                if (tile.area() < 16) continue;
                cv::meanStdDev(t.gray(tile), mean, stddev);
                if (stddev[0] >= kCueTileMinStd) t.texturedTiles.push_back(tile);
            }
        }
    }
    return t;
}

struct ResidualStats {
    double fracGood = 0.0;
    double p90 = 255.0;
    double rmse = 255.0;
};

// Robust (Huber IRLS) affine fit q ~= gain * ref + bias.  This tolerates
// global brightness/contrast changes and a small transient overlay while
// still leaving a changed cue with a large unexplained residual.
void fitLinearRobust(const cv::Mat& a, const cv::Mat& b, double& gain, double& bias) {
    gain = 1.0;
    bias = 0.0;
    if (a.empty() || b.empty() || a.size() != b.size() || a.type() != CV_8U || b.type() != CV_8U) return;
    double sa = 0.0, sb = 0.0, saa = 0.0, sab = 0.0;
    std::size_t n = 0;
    for (int y = 0; y < a.rows; ++y) {
        const uchar* pa = a.ptr<uchar>(y);
        const uchar* pb = b.ptr<uchar>(y);
        for (int x = 0; x < a.cols; ++x) {
            const double va = pa[x], vb = pb[x];
            sa += va;
            sb += vb;
            saa += va * va;
            sab += va * vb;
            ++n;
        }
    }
    if (n == 0) return;
    double ma = sa / n, mb = sb / n;
    double vara = saa / n - ma * ma;
    if (vara > 1e-6) {
        gain = (sab / n - ma * mb) / vara;
        bias = mb - gain * ma;
    }

    constexpr double delta = 12.0;
    for (int iter = 0; iter < 4; ++iter) {
        double sw = 0.0, swa = 0.0, swb = 0.0;
        for (int y = 0; y < a.rows; ++y) {
            const uchar* pa = a.ptr<uchar>(y);
            const uchar* pb = b.ptr<uchar>(y);
            for (int x = 0; x < a.cols; ++x) {
                const double r = std::fabs(static_cast<double>(pb[x]) - (gain * pa[x] + bias));
                const double w = r <= delta ? 1.0 : delta / r;
                sw += w;
                swa += w * pa[x];
                swb += w * pb[x];
            }
        }
        if (sw <= 1e-12) break;
        const double wma = swa / sw, wmb = swb / sw;
        double wvar = 0.0, wcov = 0.0;
        for (int y = 0; y < a.rows; ++y) {
            const uchar* pa = a.ptr<uchar>(y);
            const uchar* pb = b.ptr<uchar>(y);
            for (int x = 0; x < a.cols; ++x) {
                const double r = std::fabs(static_cast<double>(pb[x]) - (gain * pa[x] + bias));
                const double w = r <= delta ? 1.0 : delta / r;
                const double da = pa[x] - wma;
                wvar += w * da * da;
                wcov += w * da * (pb[x] - wmb);
            }
        }
        if (wvar <= 1e-6) break;
        const double ng = wcov / wvar;
        const double nb = wmb - ng * wma;
        if (std::fabs(ng - gain) < 1e-6 && std::fabs(nb - bias) < 1e-4) {
            gain = ng;
            bias = nb;
            break;
        }
        gain = ng;
        bias = nb;
    }
}

void singleChannelFit(const cv::Mat& ref, const cv::Mat& qry, double tol, ResidualStats& out) {
    out = ResidualStats{};
    if (ref.empty() || qry.empty() || ref.size() != qry.size() || ref.type() != CV_8U || qry.type() != CV_8U)
        return;
    double gain = 1.0, bias = 0.0;
    fitLinearRobust(ref, qry, gain, bias);

    std::vector<float> absRes;
    absRes.reserve(static_cast<std::size_t>(ref.rows) * ref.cols);
    double sumSq = 0.0;
    int good = 0;
    for (int y = 0; y < ref.rows; ++y) {
        const uchar* pa = ref.ptr<uchar>(y);
        const uchar* pb = qry.ptr<uchar>(y);
        for (int x = 0; x < ref.cols; ++x) {
            const double r = static_cast<double>(pb[x]) - (gain * pa[x] + bias);
            const double ar = std::fabs(r);
            absRes.push_back(static_cast<float>(ar));
            sumSq += r * r;
            if (ar <= tol) ++good;
        }
    }
    std::sort(absRes.begin(), absRes.end());
    out.fracGood = static_cast<double>(good) / absRes.size();
    out.p90 = absRes[static_cast<std::size_t>(0.9 * (absRes.size() - 1))];
    out.rmse = std::sqrt(sumSq / absRes.size());
}

// Per-channel affine fit; returns fraction of pixels where every active colour
// channel is within tol of the fitted reference pixel.
void colorFit(const std::array<cv::Mat, 3>& refChannels, const std::array<double, 3>& refStd,
              const std::vector<cv::Mat>& qch, double tol, ResidualStats& out) {
    out = ResidualStats{};
    struct Fit { double gain = 1.0, bias = 0.0; bool active = false; };
    std::array<Fit, 3> fits;
    for (int c = 0; c < 3; ++c) {
        if (refStd[c] < kCueMinStd) continue;
        fits[c].active = true;
        fitLinearRobust(refChannels[c], qch[c], fits[c].gain, fits[c].bias);
    }

    const int rows = refChannels[0].rows, cols = refChannels[0].cols;
    std::vector<float> absRes;
    absRes.reserve(static_cast<std::size_t>(rows) * cols);
    double sumSq = 0.0;
    int good = 0;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            double worst = 0.0;
            for (int c = 0; c < 3; ++c) {
                if (!fits[c].active) continue;
                const double r = static_cast<double>(qch[c].at<uchar>(y, x)) -
                                 (fits[c].gain * refChannels[c].at<uchar>(y, x) + fits[c].bias);
                worst = std::max(worst, std::fabs(r));
            }
            absRes.push_back(static_cast<float>(worst));
            sumSq += worst * worst;
            if (worst <= tol) ++good;
        }
    }
    std::sort(absRes.begin(), absRes.end());
    out.fracGood = static_cast<double>(good) / absRes.size();
    out.p90 = absRes[static_cast<std::size_t>(0.9 * (absRes.size() - 1))];
    out.rmse = std::sqrt(sumSq / absRes.size());
}

double gradientAgreementU8(const cv::Mat& ref, const cv::Mat& qry) {
    if (ref.empty() || qry.empty() || ref.size() != qry.size()) return 0.0;
    cv::Mat a, b, ax, ay, bx, by;
    cv::GaussianBlur(ref, a, cv::Size(3, 3), 1.0);
    cv::GaussianBlur(qry, b, cv::Size(3, 3), 1.0);
    cv::Sobel(a, ax, CV_32F, 1, 0, 3);
    cv::Sobel(a, ay, CV_32F, 0, 1, 3);
    cv::Sobel(b, bx, CV_32F, 1, 0, 3);
    cv::Sobel(b, by, CV_32F, 0, 1, 3);
    double sumW = 0.0, sumCos = 0.0;
    for (int y = 0; y < a.rows; ++y) {
        const float* pax = ax.ptr<float>(y);
        const float* pay = ay.ptr<float>(y);
        const float* pbx = bx.ptr<float>(y);
        const float* pby = by.ptr<float>(y);
        for (int x = 0; x < a.cols; ++x) {
            const double gax = pax[x], gay = pay[x], gbx = pbx[x], gby = pby[x];
            const double ma = std::sqrt(gax * gax + gay * gay);
            const double mb = std::sqrt(gbx * gbx + gby * gby);
            if (ma >= 8.0 && mb >= 8.0) {
                const double w = std::min(ma, mb);
                sumW += w;
                sumCos += w * (gax * gbx + gay * gby) / (ma * mb);
            }
        }
    }
    return sumW > 1e-9 ? sumCos / sumW : 0.0;
}

CueResult evaluateCue(const CueTemplate& t, const cv::Mat& qGray, const cv::Mat& qBgr) {
    CueResult res;
    if (t.gray.empty() || qGray.empty() || qBgr.empty()) return res;
    const cv::Rect r = t.rect;
    if (r.x < 0 || r.y < 0 || r.x + r.width > qGray.cols || r.y + r.height > qGray.rows) return res;
    if (qBgr.cols != qGray.cols || qBgr.rows != qGray.rows) return res;

    const cv::Mat qg = qGray(r);
    const cv::Mat qb = qBgr(r);

    if (t.textured) {
        res.grayNcc = pearsonU8(t.gray, qg);
        if (res.grayNcc < kCueGrayNcc) return res;

        bool anyColor = false;
        double minColor = 1.0;
        std::vector<cv::Mat> qch;
        cv::split(qb, qch);
        for (int c = 0; c < 3; ++c) {
            if (t.channelStd[c] < kCueMinStd) continue;
            const double ncc = pearsonU8(t.channels[c], qch[c]);
            minColor = std::min(minColor, ncc);
            anyColor = true;
        }
        res.colorNcc = anyColor ? minColor : res.grayNcc;
        if (anyColor && res.colorNcc < kCueColorNcc) return res;

        if (!t.texturedTiles.empty()) {
            int good = 0;
            for (const cv::Rect& tile : t.texturedTiles) {
                if (pearsonU8(t.gray(tile), qg(tile)) >= kCueTileNcc) ++good;
            }
            res.tileFrac = static_cast<double>(good) / static_cast<double>(t.texturedTiles.size());
            if (res.tileFrac < kCueTileFrac) return res;
        } else {
            res.tileFrac = 1.0;
        }
        // Correlations alone accept a different UI panel that shares the same
        // layout.  A robust per-pixel residual after a global affine fit plus
        // gradient-direction agreement rejects such look-alike cues while
        // tolerating brightness changes, noise, mild blur and a small
        // transient overlay.  Residuals are measured after a slight blur on
        // both sides so sub-pixel edge softening does not look like a change.
        cv::Mat refGraySmooth, qGraySmooth;
        cv::GaussianBlur(t.gray, refGraySmooth, cv::Size(5, 5), 1.5);
        cv::GaussianBlur(qg, qGraySmooth, cv::Size(5, 5), 1.5);
        ResidualStats gs;
        singleChannelFit(refGraySmooth, qGraySmooth, kCueGrayResidualTol, gs);

        cv::Mat refBgrSmooth, qBgrSmooth;
        cv::GaussianBlur(t.bgr, refBgrSmooth, cv::Size(5, 5), 1.5);
        cv::GaussianBlur(qb, qBgrSmooth, cv::Size(5, 5), 1.5);
        std::vector<cv::Mat> refChSmooth, qChSmooth;
        cv::split(refBgrSmooth, refChSmooth);
        cv::split(qBgrSmooth, qChSmooth);
        std::array<cv::Mat, 3> refChannels = {refChSmooth[0], refChSmooth[1], refChSmooth[2]};
        ResidualStats cs;
        colorFit(refChannels, t.channelStd, qChSmooth, kCueColorResidualTol, cs);

        const double gradAgree = gradientAgreementU8(t.gray, qg);
        if (gs.fracGood < kCueMinGrayGood || cs.fracGood < kCueMinColorGood ||
            gradAgree < kCueMinGradAgree)
            return res;

        res.score = 0.35 * std::clamp(res.grayNcc, 0.0, 1.0) +
                    0.15 * std::clamp(res.colorNcc, 0.0, 1.0) + 0.15 * res.tileFrac +
                    0.20 * std::clamp(gs.fracGood, 0.0, 1.0) + 0.15 * std::clamp(gradAgree, 0.0, 1.0);
        res.ok = true;
        return res;
    }

    // Flat cue: correlation is undefined, so require the colour patch itself
    // to be (nearly) unchanged.  One global gain/bias is fitted across the
    // three channel means, which tolerates brightness/contrast changes but
    // rejects a genuinely different flat colour.
    std::vector<cv::Mat> qch;
    cv::split(qb, qch);
    std::array<double, 3> qMean{};
    for (int c = 0; c < 3; ++c) {
        cv::Scalar mean, sd;
        cv::meanStdDev(qch[c], mean, sd);
        qMean[c] = mean[0];
    }
    double mr = (t.channelMean[0] + t.channelMean[1] + t.channelMean[2]) / 3.0;
    double mq = (qMean[0] + qMean[1] + qMean[2]) / 3.0;
    double varR = 0.0, covRQ = 0.0;
    for (int c = 0; c < 3; ++c) {
        varR += (t.channelMean[c] - mr) * (t.channelMean[c] - mr);
        covRQ += (t.channelMean[c] - mr) * (qMean[c] - mq);
    }
    double gain = varR > 1e-6 ? covRQ / varR : 1.0;
    if (gain < 0.4 || gain > 2.0) return res;
    const double bias = mq - gain * mr;
    double maxMeanResidual = 0.0;
    for (int c = 0; c < 3; ++c) {
        maxMeanResidual = std::max(maxMeanResidual, std::abs(qMean[c] - (gain * t.channelMean[c] + bias)));
    }
    const double mae = meanAbsDiffAffineU8(t.bgr, qb, gain, bias);
    if (mae > kFlatMaeTol || maxMeanResidual > kFlatMeanTol) return res;
    res.grayNcc = 1.0 - std::min(1.0, mae / 255.0);
    res.colorNcc = 1.0 - std::min(1.0, maxMeanResidual / 255.0);
    res.tileFrac = 1.0;
    res.score = 0.5 * res.grayNcc + 0.5 * res.colorNcc;
    res.ok = true;
    return res;
}

// ---------------------------------------------------------------------------
// Feature extraction and matching
// ---------------------------------------------------------------------------

bool extractFeatures(const cv::Mat& gray, const cv::Mat& mask, std::vector<cv::KeyPoint>& keypoints,
                     cv::Mat& descriptors) {
    keypoints.clear();
    descriptors.release();
    if (gray.empty() || gray.type() != CV_8U || mask.size() != gray.size()) return false;
    if (cv::countNonZero(mask) == 0) return false;

    cv::Ptr<cv::SIFT> sift = cv::SIFT::create(kMaxFeatures, 3, kSiftContrast, 12.0, 1.6);
    sift->detectAndCompute(gray, mask, keypoints, descriptors);
    if (descriptors.empty() || keypoints.empty() || descriptors.rows != static_cast<int>(keypoints.size()) ||
        descriptors.type() != CV_32F)
        return false;
    return true;
}

struct MatchPoint {
    cv::Point2f ref;
    cv::Point2f query;
    float distance = 0.0f;
};

// Matches terrain features, excluding query keypoints inside the static cue.
// Ratio test + mutual-nearest check keeps the match set clean and one-to-one.
// The brute-force L2 pass uses core's GEMM and a top-2 scan, avoiding any
// descriptor-matcher/FLANN API from this module.
bool matchFeatures(const std::vector<cv::KeyPoint>& qKeypoints, const cv::Mat& qDescriptors,
                   const std::vector<cv::KeyPoint>& rKeypoints, const cv::Mat& rDescriptors,
                   const cv::Rect& qCueExcluded, std::vector<MatchPoint>& out) {
    out.clear();
    if (qKeypoints.size() < 2 || rKeypoints.size() < 2 || qDescriptors.rows != static_cast<int>(qKeypoints.size()) ||
        rDescriptors.rows != static_cast<int>(rKeypoints.size()) || qDescriptors.type() != CV_32F ||
        rDescriptors.type() != CV_32F || qDescriptors.cols != rDescriptors.cols)
        return false;

    // Filter the query descriptor set once for this island's cue.
    std::vector<int> qIndex;
    qIndex.reserve(qKeypoints.size());
    for (int i = 0; i < static_cast<int>(qKeypoints.size()); ++i) {
        if (!insideRect(qKeypoints[i].pt, qCueExcluded)) qIndex.push_back(i);
    }
    if (qIndex.size() < 2) return false;

    const int nq = static_cast<int>(qIndex.size());
    const int nr = rDescriptors.rows;
    const int dim = qDescriptors.cols;
    cv::Mat qSub(nq, dim, CV_32F);
    std::vector<cv::KeyPoint> qSubKp;
    qSubKp.reserve(nq);
    for (int row = 0; row < nq; ++row) {
        qDescriptors.row(qIndex[row]).copyTo(qSub.row(row));
        qSubKp.push_back(qKeypoints[qIndex[row]]);
    }

    // Squared L2 distance matrix: |q|^2 + |r|^2 - 2 q.r.
    cv::Mat dots;
    cv::gemm(qSub, rDescriptors, -2.0, cv::noArray(), 0.0, dots, cv::GEMM_2_T);
    if (dots.rows != nq || dots.cols != nr) return false;

    std::vector<float> qNorm(nq, 0.0f), rNorm(nr, 0.0f);
    for (int i = 0; i < nq; ++i) {
        const float* p = qSub.ptr<float>(i);
        float s = 0.0f;
        for (int k = 0; k < dim; ++k) s += p[k] * p[k];
        qNorm[i] = s;
    }
    for (int j = 0; j < nr; ++j) {
        const float* p = rDescriptors.ptr<float>(j);
        float s = 0.0f;
        for (int k = 0; k < dim; ++k) s += p[k] * p[k];
        rNorm[j] = s;
    }

    constexpr float inf = std::numeric_limits<float>::infinity();
    std::vector<int> best1(nq, -1), best2(nq, -1);
    std::vector<float> d1sq(nq, inf), d2sq(nq, inf);
    std::vector<int> reverseBest(nr, -1);
    std::vector<float> reverseDsq(nr, inf);

    for (int i = 0; i < nq; ++i) {
        const float* row = dots.ptr<float>(i);
        const float qi = qNorm[i];
        for (int j = 0; j < nr; ++j) {
            const float d2 = std::max(0.0f, qi + rNorm[j] + row[j]);
            if (d2 < d1sq[i]) {
                d2sq[i] = d1sq[i];
                best2[i] = best1[i];
                d1sq[i] = d2;
                best1[i] = j;
            } else if (d2 < d2sq[i]) {
                d2sq[i] = d2;
                best2[i] = j;
            }
            if (d2 < reverseDsq[j]) {
                reverseDsq[j] = d2;
                reverseBest[j] = i;
            }
        }
    }

    const float ratio2 = static_cast<float>(kRatioTest * kRatioTest);
    const float maxDist2 = kMaxDescriptorDistance * kMaxDescriptorDistance;
    for (int i = 0; i < nq; ++i) {
        const int j = best1[i];
        if (j < 0 || best2[i] < 0) continue;
        if (reverseBest[j] != i) continue;
        if (d1sq[i] > maxDist2) continue;
        if (d2sq[i] <= 1e-12f || d1sq[i] >= ratio2 * d2sq[i]) continue;
        out.push_back({rKeypoints[j].pt, qSubKp[i].pt, std::sqrt(d1sq[i])});
    }
    return out.size() >= 2;
}

// ---------------------------------------------------------------------------
// Zero-rotation similarity (scale + translation) RANSAC
// ---------------------------------------------------------------------------

struct Model {
    double s = 1.0;
    double tx = 0.0;
    double ty = 0.0;
};

double modelScore(const Model& m, const std::vector<MatchPoint>& pts, int& count) {
    const double t2 = kRansacThreshold * kRansacThreshold;
    double msac = 0.0;
    int c = 0;
    for (const MatchPoint& p : pts) {
        const double ex = m.s * p.ref.x + m.tx - p.query.x;
        const double ey = m.s * p.ref.y + m.ty - p.query.y;
        const double d2 = ex * ex + ey * ey;
        if (d2 <= t2) {
            ++c;
            msac += 1.0 - d2 / t2;
        }
    }
    count = c;
    return msac;
}

bool modelFromPair(const MatchPoint& a, const MatchPoint& b, Model& m) {
    const double drx = static_cast<double>(b.ref.x) - a.ref.x;
    const double dry = static_cast<double>(b.ref.y) - a.ref.y;
    const double dqx = static_cast<double>(b.query.x) - a.query.x;
    const double dqy = static_cast<double>(b.query.y) - a.query.y;
    const double dr2 = drx * drx + dry * dry;
    const double dq2 = dqx * dqx + dqy * dqy;
    if (dr2 < kMinPairBaseline * kMinPairBaseline || dq2 < 1e-9) return false;

    // The model has no rotation.  Reject pairs whose displacement already
    // disagrees strongly in direction; this only prunes bad hypotheses.
    const double dot = dqx * drx + dqy * dry;
    if (dot <= 0.0 || dot < 0.96 * std::sqrt(dr2 * dq2)) return false;

    const double s = dot / dr2;
    if (!(s >= kMinScale && s <= kMaxScale)) return false;
    m.s = s;
    m.tx = 0.5 * ((a.query.x - s * a.ref.x) + (b.query.x - s * b.ref.x));
    m.ty = 0.5 * ((a.query.y - s * a.ref.y) + (b.query.y - s * b.ref.y));
    return true;
}

double translationTolerance(int w, int h) {
    return std::max(6.0, 0.012 * std::hypot(static_cast<double>(w), static_cast<double>(h)));
}

bool sameMode(const Model& a, const Model& b, double scaleTol, double transTol) {
    const double relScale = std::fabs(a.s - b.s) / std::max(a.s, b.s);
    const double dt = std::hypot(a.tx - b.tx, a.ty - b.ty);
    return relScale < scaleTol && dt < transTol;
}

bool weightedFit(const std::vector<MatchPoint>& pts, const std::vector<int>& indices,
                 const std::vector<double>& weights, Model& out) {
    double sw = 0.0, srx = 0.0, sry = 0.0, sqx = 0.0, sqy = 0.0;
    for (std::size_t k = 0; k < indices.size(); ++k) {
        const double w = weights[k];
        const MatchPoint& p = pts[indices[k]];
        sw += w;
        srx += w * p.ref.x;
        sry += w * p.ref.y;
        sqx += w * p.query.x;
        sqy += w * p.query.y;
    }
    if (sw <= 1e-12) return false;
    const double mrx = srx / sw, mry = sry / sw, mqx = sqx / sw, mqy = sqy / sw;

    double num = 0.0, den = 0.0;
    for (std::size_t k = 0; k < indices.size(); ++k) {
        const double w = weights[k];
        const MatchPoint& p = pts[indices[k]];
        const double drx = p.ref.x - mrx, dry = p.ref.y - mry;
        const double dqx = p.query.x - mqx, dqy = p.query.y - mqy;
        num += w * (drx * dqx + dry * dqy);
        den += w * (drx * drx + dry * dry);
    }
    if (den <= 1e-9) return false;
    const double s = num / den;
    if (!(s >= kMinScale && s <= kMaxScale)) return false;
    out.s = s;
    out.tx = mqx - s * mrx;
    out.ty = mqy - s * mry;
    return true;
}

struct Candidate {
    Model model;
    std::vector<int> inliers;
    int count = 0;
    double msac = 0.0;
    double quality = 0.0;
};

void collectInliers(const Model& m, const std::vector<MatchPoint>& pts, std::vector<int>& inliers,
                    std::vector<double>& residuals, double& msac) {
    inliers.clear();
    residuals.clear();
    msac = 0.0;
    const double t2 = kRansacThreshold * kRansacThreshold;
    for (int i = 0; i < static_cast<int>(pts.size()); ++i) {
        const MatchPoint& p = pts[i];
        const double ex = m.s * p.ref.x + m.tx - p.query.x;
        const double ey = m.s * p.ref.y + m.ty - p.query.y;
        const double d2 = ex * ex + ey * ey;
        if (d2 <= t2) {
            inliers.push_back(i);
            residuals.push_back(std::sqrt(d2));
            msac += 1.0 - d2 / t2;
        }
    }
}

bool refineModel(const Model& initial, const std::vector<MatchPoint>& pts, Candidate& out) {
    Model cur = initial;
    std::vector<int> inliers;
    std::vector<double> residuals;
    double msac = 0.0;

    for (int iter = 0; iter < 6; ++iter) {
        collectInliers(cur, pts, inliers, residuals, msac);
        if (inliers.size() < 2) return false;
        std::vector<double> weights(inliers.size(), 1.0);
        if (iter > 0) {
            for (std::size_t k = 0; k < inliers.size(); ++k) {
                const double r = residuals[k];
                weights[k] = r <= 1.5 ? 1.0 : 1.5 / r;
            }
        }
        Model next;
        if (!weightedFit(pts, inliers, weights, next)) {
            if (iter == 0) return false;
            break;
        }
        const double ds = std::fabs(next.s - cur.s) / std::max(next.s, cur.s);
        const double dt = std::hypot(next.tx - cur.tx, next.ty - cur.ty);
        cur = next;
        if (iter > 0 && ds < 1e-6 && dt < 1e-4) break;
    }

    collectInliers(cur, pts, inliers, residuals, msac);
    if (static_cast<int>(inliers.size()) < kMinInliers) return false;
    out.model = cur;
    out.inliers = std::move(inliers);
    out.count = static_cast<int>(out.inliers.size());
    out.msac = msac;
    return true;
}

struct Coverage {
    bool ok = false;
    int cells = 0;
    int rows = 0;
    int cols = 0;
    double maxShare = 1.0;
    double bboxW = 0.0;
    double bboxH = 0.0;
    double hullArea = 0.0;
};

Coverage coverageStats(const std::vector<cv::Point2f>& points, const cv::Rect2d& region) {
    Coverage c;
    if (points.size() < 2 || region.width <= 1e-6 || region.height <= 1e-6) return c;

    int counts[kCoverageGrid][kCoverageGrid] = {};
    std::vector<cv::Point2f> clamped;
    clamped.reserve(points.size());
    double minx = std::numeric_limits<double>::max();
    double miny = std::numeric_limits<double>::max();
    double maxx = std::numeric_limits<double>::lowest();
    double maxy = std::numeric_limits<double>::lowest();

    for (const cv::Point2f& p : points) {
        const double x = std::clamp(static_cast<double>(p.x), region.x, region.x + region.width);
        const double y = std::clamp(static_cast<double>(p.y), region.y, region.y + region.height);
        clamped.emplace_back(static_cast<float>(x), static_cast<float>(y));
        minx = std::min(minx, x);
        maxx = std::max(maxx, x);
        miny = std::min(miny, y);
        maxy = std::max(maxy, y);
        const int cx = std::clamp(static_cast<int>((x - region.x) / region.width * kCoverageGrid), 0,
                                  kCoverageGrid - 1);
        const int cy = std::clamp(static_cast<int>((y - region.y) / region.height * kCoverageGrid), 0,
                                  kCoverageGrid - 1);
        ++counts[cy][cx];
    }

    int maxCount = 0;
    int rows = 0, cols = 0;
    for (int gy = 0; gy < kCoverageGrid; ++gy) {
        bool rowUsed = false;
        for (int gx = 0; gx < kCoverageGrid; ++gx) {
            if (counts[gy][gx] > 0) {
                ++c.cells;
                rowUsed = true;
                maxCount = std::max(maxCount, counts[gy][gx]);
            }
        }
        if (rowUsed) ++rows;
    }
    for (int gx = 0; gx < kCoverageGrid; ++gx) {
        for (int gy = 0; gy < kCoverageGrid; ++gy) {
            if (counts[gy][gx] > 0) {
                ++cols;
                break;
            }
        }
    }

    std::vector<cv::Point2f> hull;
    cv::convexHull(clamped, hull);
    const double hullArea = hull.size() >= 3 ? std::fabs(cv::contourArea(hull)) : 0.0;

    c.rows = rows;
    c.cols = cols;
    c.maxShare = static_cast<double>(maxCount) / static_cast<double>(points.size());
    c.bboxW = (maxx - minx) / region.width;
    c.bboxH = (maxy - miny) / region.height;
    c.hullArea = hullArea / (region.width * region.height);
    c.ok = c.cells >= kMinCoverageCells && c.rows >= 2 && c.cols >= 2 && c.maxShare <= kMaxCellShare &&
           c.bboxW >= kMinBboxFrac && c.bboxH >= kMinBboxFrac && c.hullArea >= kMinHullFrac;
    return c;
}

cv::Rect2d overlapInQuery(const Model& m, int w, int h) {
    return cv::Rect2d(m.tx, m.ty, m.s * w, m.s * h) & cv::Rect2d(0.0, 0.0, w, h);
}

cv::Rect2d overlapInReference(const Model& m, int w, int h) {
    return cv::Rect2d(-m.tx / m.s, -m.ty / m.s, w / m.s, h / m.s) & cv::Rect2d(0.0, 0.0, w, h);
}

// ---------------------------------------------------------------------------
// Dense terrain verification
// ---------------------------------------------------------------------------

struct PhotoResult {
    bool ok = false;
    double score = 0.0;
    double grayNcc = 0.0;
    double gradAgree = 0.0;
    double tileFrac = 0.0;
    int texturedTiles = 0;
    int goodTiles = 0;
    int validPixels = 0;
};

struct IslandRef {
    std::string island;
    cv::Size size;
    int workW = 0;
    int workH = 0;
    double sx = 1.0;
    double sy = 1.0;
    cv::Rect cueWorkExcluded;
    cv::Mat grayWork;
    cv::Mat maskWork;
    std::vector<cv::KeyPoint> keypoints;
    cv::Mat descriptors;
    CueTemplate cue;
};

// Warps the reference terrain into the query and checks that structure agrees
// densely, not just at the sparse RANSAC inliers.  This rejects static-UI
// identity alignments and accidental descriptor coincidences.
PhotoResult verifyTerrain(const IslandRef& ref, const cv::Mat& qGrayWork, const cv::Mat& qMask, const Model& m,
                          const cv::Rect2d& overlapQ) {
    PhotoResult res;
    const int W = qGrayWork.cols;
    const int H = qGrayWork.rows;

    const cv::Mat M = (cv::Mat_<double>(2, 3) << m.s, 0.0, m.tx, 0.0, m.s, m.ty);
    cv::Mat warped, warpedMask;
    cv::warpAffine(ref.grayWork, warped, M, qGrayWork.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT,
                   cv::Scalar(0));
    cv::warpAffine(ref.maskWork, warpedMask, M, qGrayWork.size(), cv::INTER_NEAREST, cv::BORDER_CONSTANT,
                   cv::Scalar(0));

    cv::Mat valid;
    cv::bitwise_and(warpedMask, qMask, valid);
    // Remove interpolation / blur bleed around the cue and warp boundary.
    cv::erode(valid, valid, cv::getStructuringElement(cv::MORPH_RECT, cv::Size(5, 5)));
    res.validPixels = cv::countNonZero(valid);
    if (res.validPixels < kPhotoMinValidPixels) return res;

    cv::Mat a, b;
    cv::GaussianBlur(warped, a, cv::Size(5, 5), 1.2);
    cv::GaussianBlur(qGrayWork, b, cv::Size(5, 5), 1.2);

    cv::Mat ax, ay, bx, by;
    cv::Sobel(a, ax, CV_32F, 1, 0, 3);
    cv::Sobel(a, ay, CV_32F, 0, 1, 3);
    cv::Sobel(b, bx, CV_32F, 1, 0, 3);
    cv::Sobel(b, by, CV_32F, 0, 1, 3);

    double sa = 0.0, sb = 0.0, saa = 0.0, sbb = 0.0, sab = 0.0;
    double sumW = 0.0, sumCos = 0.0;
    int n = 0, gradN = 0;
    for (int y = 0; y < H; ++y) {
        const uchar* vm = valid.ptr<uchar>(y);
        const uchar* pa = a.ptr<uchar>(y);
        const uchar* pb = b.ptr<uchar>(y);
        const float* pax = ax.ptr<float>(y);
        const float* pay = ay.ptr<float>(y);
        const float* pbx = bx.ptr<float>(y);
        const float* pby = by.ptr<float>(y);
        for (int x = 0; x < W; ++x) {
            if (!vm[x]) continue;
            const double va = pa[x];
            const double vb = pb[x];
            sa += va;
            sb += vb;
            saa += va * va;
            sbb += vb * vb;
            sab += va * vb;
            ++n;

            const double gax = pax[x], gay = pay[x];
            const double gbx = pbx[x], gby = pby[x];
            const double ma = std::sqrt(gax * gax + gay * gay);
            const double mb = std::sqrt(gbx * gbx + gby * gby);
            if (ma >= 8.0 && mb >= 8.0) {
                const double cosv = (gax * gbx + gay * gby) / (ma * mb);
                const double w = std::min(ma, mb);
                sumW += w;
                sumCos += w * cosv;
                ++gradN;
            }
        }
    }
    if (n < kPhotoMinValidPixels) return res;
    const double meanA = sa / n, meanB = sb / n;
    const double varA = saa / n - meanA * meanA;
    const double varB = sbb / n - meanB * meanB;
    const double cov = sab / n - meanA * meanB;
    if (varA < 4.0 || varB < 4.0) return res; // std below ~2: no terrain signal
    res.grayNcc = cov / std::sqrt(varA * varB);

    if (gradN < std::max(64, static_cast<int>(0.02 * n)) || sumW <= 1e-9) return res;
    res.gradAgree = sumCos / sumW;

    // Tile support over the actual overlap region.
    const int rx0 = std::clamp(static_cast<int>(std::floor(overlapQ.x)), 0, W);
    const int ry0 = std::clamp(static_cast<int>(std::floor(overlapQ.y)), 0, H);
    const int rx1 = std::clamp(static_cast<int>(std::ceil(overlapQ.x + overlapQ.width)), 0, W);
    const int ry1 = std::clamp(static_cast<int>(std::ceil(overlapQ.y + overlapQ.height)), 0, H);
    if (rx1 - rx0 < 8 || ry1 - ry0 < 8) return res;

    for (int gy = 0; gy < kPhotoTileGrid; ++gy) {
        const int y0 = ry0 + (ry1 - ry0) * gy / kPhotoTileGrid;
        const int y1 = ry0 + (ry1 - ry0) * (gy + 1) / kPhotoTileGrid;
        for (int gx = 0; gx < kPhotoTileGrid; ++gx) {
            const int x0 = rx0 + (rx1 - rx0) * gx / kPhotoTileGrid;
            const int x1 = rx0 + (rx1 - rx0) * (gx + 1) / kPhotoTileGrid;
            const int tileArea = (x1 - x0) * (y1 - y0);
            if (tileArea <= 0) continue;

            double tsa = 0.0, tsb = 0.0, tsaa = 0.0, tsbb = 0.0, tsab = 0.0;
            int tn = 0;
            for (int y = y0; y < y1; ++y) {
                const uchar* vm = valid.ptr<uchar>(y);
                const uchar* pa = a.ptr<uchar>(y);
                const uchar* pb = b.ptr<uchar>(y);
                for (int x = x0; x < x1; ++x) {
                    if (!vm[x]) continue;
                    const double va = pa[x], vb = pb[x];
                    tsa += va;
                    tsb += vb;
                    tsaa += va * va;
                    tsbb += vb * vb;
                    tsab += va * vb;
                    ++tn;
                }
            }
            if (tn < std::max(64, tileArea / 5)) continue;
            const double tma = tsa / tn, tmb = tsb / tn;
            const double tva = tsaa / tn - tma * tma;
            const double tvb = tsbb / tn - tmb * tmb;
            if (tva < 9.0 || tvb < 9.0) continue; // std below 3: skip flat tile
            ++res.texturedTiles;
            const double ncc = (tsab / tn - tma * tmb) / std::sqrt(tva * tvb);
            if (ncc >= kPhotoTileNcc) ++res.goodTiles;
        }
    }
    if (res.texturedTiles > 0) res.tileFrac = static_cast<double>(res.goodTiles) / res.texturedTiles;

    res.ok = res.grayNcc >= kPhotoGrayNcc && res.gradAgree >= kPhotoGradAgree &&
             res.texturedTiles >= kPhotoMinTexturedTiles && res.tileFrac >= kPhotoTileFrac;
    res.score = 0.5 * std::clamp(res.grayNcc, 0.0, 1.0) + 0.5 * std::clamp(res.gradAgree, 0.0, 1.0);
    return res;
}

// ---------------------------------------------------------------------------
// Candidate generation and evaluation
// ---------------------------------------------------------------------------

struct EvaluatedCandidate {
    Model model;
    int count = 0;
    double msac = 0.0;
    double quality = 0.0;
    double photoScore = 0.0;
};

std::vector<Model> collectRawModes(const std::vector<MatchPoint>& matches, int W, int H) {
    const int n = static_cast<int>(matches.size());
    if (n < 2) return {};

    const double transTol = translationTolerance(W, H);
    std::vector<Model> modes;
    std::vector<double> scores;
    modes.reserve(kMaxRawModes);
    scores.reserve(kMaxRawModes);

    auto consider = [&](const MatchPoint& a, const MatchPoint& b) {
        Model m;
        if (!modelFromPair(a, b, m)) return;
        int count = 0;
        const double msac = modelScore(m, matches, count);
        if (count < 2) return;
        const double score = static_cast<double>(count) + msac;

        for (std::size_t k = 0; k < modes.size(); ++k) {
            if (sameMode(m, modes[k], 0.05, transTol)) {
                if (score > scores[k]) {
                    modes[k] = m;
                    scores[k] = score;
                }
                return;
            }
        }
        if (static_cast<int>(modes.size()) < kMaxRawModes) {
            modes.push_back(m);
            scores.push_back(score);
            return;
        }
        int worst = 0;
        for (int k = 1; k < static_cast<int>(modes.size()); ++k) {
            if (scores[k] < scores[worst]) worst = k;
        }
        if (score > scores[worst]) {
            modes[worst] = m;
            scores[worst] = score;
        }
    };

    if (n <= 70) {
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) consider(matches[i], matches[j]);
        }
    } else {
        std::mt19937 rng(0xC0FFEEu + static_cast<std::uint32_t>(n) * 2654435761u);
        std::uniform_int_distribution<int> pick(0, n - 1);
        for (int k = 0; k < kHypothesisCount; ++k) {
            const int i = pick(rng);
            int j = pick(rng);
            if (i == j) j = (j + 1) % n;
            consider(matches[i], matches[j]);
        }
    }

    std::vector<int> order(modes.size());
    for (int i = 0; i < static_cast<int>(order.size()); ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](int a, int b) { return scores[a] > scores[b]; });
    std::vector<Model> out;
    for (int idx : order) {
        if (static_cast<int>(out.size()) >= kRefineModes) break;
        out.push_back(modes[idx]);
    }
    return out;
}

std::vector<EvaluatedCandidate> evaluateCandidates(const IslandRef& ref, const std::vector<MatchPoint>& matches,
                                                   int W, int H, const cv::Mat& qGrayWork,
                                                   const cv::Mat& qMask) {
    std::vector<EvaluatedCandidate> result;
    const std::vector<Model> raw = collectRawModes(matches, W, H);
    if (raw.empty()) return result;

    std::vector<Candidate> refined;
    refined.reserve(raw.size());
    for (const Model& m : raw) {
        Candidate c;
        if (refineModel(m, matches, c)) refined.push_back(std::move(c));
    }
    if (refined.empty()) return result;

    // Merge modes that converged onto the same pose.
    const double transTol = translationTolerance(W, H);
    std::vector<Candidate> unique;
    unique.reserve(refined.size());
    for (Candidate& c : refined) {
        bool merged = false;
        for (Candidate& u : unique) {
            if (sameMode(c.model, u.model, kMinModelDistinctScale, transTol)) {
                if (c.count > u.count || (c.count == u.count && c.msac > u.msac)) u = std::move(c);
                merged = true;
                break;
            }
        }
        if (!merged) unique.push_back(std::move(c));
    }
    std::sort(unique.begin(), unique.end(), [](const Candidate& a, const Candidate& b) {
        if (a.count != b.count) return a.count > b.count;
        return a.msac > b.msac;
    });

    const double frameArea = static_cast<double>(W) * H;
    int evaluated = 0;
    for (const Candidate& c : unique) {
        if (evaluated >= kMaxValidModes) break;
        ++evaluated;
        if (c.count < kMinInliers) continue;

        const cv::Rect2d oq = overlapInQuery(c.model, W, H);
        const cv::Rect2d orr = overlapInReference(c.model, W, H);
        if (oq.width <= 0.0 || oq.height <= 0.0 || orr.width <= 0.0 || orr.height <= 0.0) continue;
        if (oq.area() < kMinOverlapFrac * frameArea || orr.area() < kMinOverlapFrac * frameArea) continue;

        std::vector<cv::Point2f> refPts, qryPts;
        refPts.reserve(c.inliers.size());
        qryPts.reserve(c.inliers.size());
        for (int idx : c.inliers) {
            refPts.push_back(matches[idx].ref);
            qryPts.push_back(matches[idx].query);
        }
        if (!coverageStats(refPts, orr).ok || !coverageStats(qryPts, oq).ok) continue;

        PhotoResult photo = verifyTerrain(ref, qGrayWork, qMask, c.model, oq);
        if (!photo.ok) continue;

        EvaluatedCandidate ec;
        ec.model = c.model;
        ec.count = c.count;
        ec.msac = c.msac;
        ec.photoScore = photo.score;
        ec.quality = static_cast<double>(c.count) * (0.65 + 0.35 * photo.score);
        result.push_back(ec);
    }

    std::sort(result.begin(), result.end(), [](const EvaluatedCandidate& a, const EvaluatedCandidate& b) {
        if (std::fabs(a.quality - b.quality) > 1e-9) return a.quality > b.quality;
        if (a.count != b.count) return a.count > b.count;
        return a.msac > b.msac;
    });
    return result;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

struct Registration::Impl {
    std::vector<IslandRef> refs;
};

Registration::Registration() : impl_(std::make_unique<Impl>()) {}
Registration::~Registration() = default;
Registration::Registration(Registration&&) noexcept = default;
Registration& Registration::operator=(Registration&&) noexcept = default;

void Registration::add(std::string island, const cv::Mat& bgra, cv::Rect cue) {
    if (!impl_ || island.empty() || bgra.empty() || bgra.depth() != CV_8U) return;
    if (cue.width < 8 || cue.height < 8) return;
    if (cue.x < 0 || cue.y < 0 || static_cast<long long>(cue.x) + cue.width > bgra.cols ||
        static_cast<long long>(cue.y) + cue.height > bgra.rows)
        return;

    cv::Mat grayOrig, bgrOrig;
    if (!toGrayAndBgr(bgra, grayOrig, bgrOrig)) return;

    const int cols = bgra.cols;
    const int rows = bgra.rows;
    const double ws = std::min(1.0, static_cast<double>(kMaxWorkDim) / std::max(cols, rows));
    const int ww = std::max(1, static_cast<int>(std::lround(cols * ws)));
    const int hh = std::max(1, static_cast<int>(std::lround(rows * ws)));

    IslandRef ref;
    ref.island = island;
    ref.size = bgra.size();
    ref.workW = ww;
    ref.workH = hh;
    ref.sx = static_cast<double>(ww) / cols;
    ref.sy = static_cast<double>(hh) / rows;
    ref.cue = makeCueTemplate(grayOrig, bgrOrig, cue);
    ref.cueWorkExcluded = cueWorkRect(cue, ref.sx, ref.sy, ww, hh);
    ref.grayWork = resizeGray(grayOrig, ww, hh);
    ref.maskWork = makeTerrainMask(cv::Size(ww, hh), ref.cueWorkExcluded);

    if (!extractFeatures(ref.grayWork, ref.maskWork, ref.keypoints, ref.descriptors)) return;
    if (static_cast<int>(ref.keypoints.size()) < kMinInliers) return;

    for (IslandRef& existing : impl_->refs) {
        if (existing.island == island) {
            existing = std::move(ref); // one reference per island: replace
            return;
        }
    }
    impl_->refs.push_back(std::move(ref));
}

std::optional<Match> Registration::locate(const cv::Mat& bgra) {
    if (!impl_ || impl_->refs.empty() || bgra.empty() || bgra.depth() != CV_8U) return std::nullopt;

    cv::Mat grayOrig, bgrOrig;
    if (!toGrayAndBgr(bgra, grayOrig, bgrOrig)) return std::nullopt;

    // Cue first: it is cheap and rejects islands whose static UI is absent or
    // changed before any terrain work is done.
    struct CuePassed {
        const IslandRef* ref;
        double cueScore;
    };
    std::vector<CuePassed> passed;
    for (const IslandRef& ref : impl_->refs) {
        if (ref.size != bgra.size()) continue;
        const CueResult cue = evaluateCue(ref.cue, grayOrig, bgrOrig);
        if (cue.ok) passed.push_back({&ref, cue.score});
    }
    if (passed.empty()) return std::nullopt;

    const int cols = bgra.cols;
    const int rows = bgra.rows;
    const double ws = std::min(1.0, static_cast<double>(kMaxWorkDim) / std::max(cols, rows));
    const int ww = std::max(1, static_cast<int>(std::lround(cols * ws)));
    const int hh = std::max(1, static_cast<int>(std::lround(rows * ws)));
    const double qsx = static_cast<double>(ww) / cols;
    const double qsy = static_cast<double>(hh) / rows;

    const cv::Mat qGrayWork = resizeGray(grayOrig, ww, hh);
    // Static UI rectangles are not terrain.  Mask every cue that matched so
    // high-contrast UI text cannot consume the query's feature budget.
    cv::Mat qTerrainMask = makeTerrainMask(cv::Size(ww, hh), cv::Rect());
    for (const CuePassed& cp : passed) {
        if (cp.ref->workW != ww || cp.ref->workH != hh) continue;
        const cv::Rect r = cp.ref->cueWorkExcluded & cv::Rect(0, 0, ww, hh);
        if (r.width > 0 && r.height > 0) qTerrainMask(r).setTo(0);
    }
    std::vector<cv::KeyPoint> qKeypoints;
    cv::Mat qDescriptors;
    if (!extractFeatures(qGrayWork, qTerrainMask, qKeypoints, qDescriptors)) return std::nullopt;
    if (static_cast<int>(qKeypoints.size()) < kMinInliers) return std::nullopt;

    struct IslandResult {
        std::string island;
        bool ambiguous = false;
        EvaluatedCandidate best;
    };
    std::vector<IslandResult> results;
    results.reserve(passed.size());

    for (const CuePassed& cp : passed) {
        const IslandRef& ref = *cp.ref;
        if (ref.workW != ww || ref.workH != hh || std::fabs(ref.sx - qsx) > 1e-9 ||
            std::fabs(ref.sy - qsy) > 1e-9)
            continue;

        std::vector<MatchPoint> matches;
        if (!matchFeatures(qKeypoints, qDescriptors, ref.keypoints, ref.descriptors, ref.cueWorkExcluded,
                           matches) ||
            static_cast<int>(matches.size()) < kMinInliers)
            continue;

        const cv::Mat qMask = makeTerrainMask(cv::Size(ww, hh), ref.cueWorkExcluded);
        std::vector<EvaluatedCandidate> valid =
            evaluateCandidates(ref, matches, ww, hh, qGrayWork, qMask);
        if (valid.empty()) continue;

        IslandResult ir;
        ir.island = ref.island;
        ir.best = std::move(valid.front());
        if (valid.size() >= 2) {
            const EvaluatedCandidate& a = valid[0];
            const EvaluatedCandidate& b = valid[1];
            ir.ambiguous = b.count >= kAmbiguityCountRatio * a.count &&
                           b.quality >= kAmbiguityQualityRatio * a.quality;
        }
        results.push_back(std::move(ir));
    }

    if (results.empty()) return std::nullopt;
    std::stable_sort(results.begin(), results.end(), [](const IslandResult& a, const IslandResult& b) {
        if (std::fabs(a.best.quality - b.best.quality) > 1e-9) return a.best.quality > b.best.quality;
        if (a.best.count != b.best.count) return a.best.count > b.best.count;
        return a.best.msac > b.best.msac;
    });

    // Two near-equally strong poses for the best island: do not guess.
    if (results.front().ambiguous) return std::nullopt;

    // Two different islands explaining the frame nearly equally well: do not
    // guess either (e.g. shared terrain artwork or duplicated references).
    if (results.size() >= 2) {
        const EvaluatedCandidate& a = results[0].best;
        const EvaluatedCandidate& b = results[1].best;
        if (b.count >= kAmbiguityCountRatio * a.count &&
            b.quality >= kAmbiguityQualityRatio * a.quality)
            return std::nullopt;
    }

    const EvaluatedCandidate& best = results.front().best;
    Match match;
    match.island = results.front().island;
    match.scale = best.model.s;
    // Work coordinates use x*sx and y*sy; the uniform scale is unchanged, and
    // the translation converts back independently per axis.
    match.dx = best.model.tx / qsx;
    match.dy = best.model.ty / qsy;
    return match;
}
