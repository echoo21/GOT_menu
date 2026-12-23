// Synthetic tests for the map alignment module.  Own main, no test framework.
//
// Reference frames are procedural terrain images with a static screen-fixed
// UI "cue" drawn on top.  Query frames warp only the terrain (known scale and
// translation), then paste the same static cue back at its original location.

#include "registration.h"

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

constexpr int kFrameW = 800;
constexpr int kFrameH = 600;
const cv::Rect kCueRect(28, 28, 176, 80);

int g_failures = 0;

void check(bool condition, const std::string& test, const std::string& detail = {}) {
    if (condition) {
        std::cout << "[ PASS ] " << test << (detail.empty() ? "" : " - " + detail) << '\n';
        return;
    }
    ++g_failures;
    std::cout << "[ FAIL ] " << test << (detail.empty() ? "" : " - " + detail) << '\n';
}

std::string matchText(const std::optional<Match>& m) {
    if (!m) return "nullopt";
    return "island=" + m->island + " scale=" + std::to_string(m->scale) + " dx=" + std::to_string(m->dx) +
           " dy=" + std::to_string(m->dy);
}

// ---------------------------------------------------------------------------
// Synthetic scene generation
// ---------------------------------------------------------------------------

cv::Mat makeTerrain(int w, int h, std::uint32_t seed) {
    cv::RNG rng(seed);
    cv::Mat acc(h, w, CV_32FC3, cv::Scalar::all(0.0));

    const int scales[] = {96, 48, 24, 12, 6};
    const float weights[] = {0.32f, 0.25f, 0.20f, 0.14f, 0.09f};
    for (int i = 0; i < 5; ++i) {
        const int gw = std::max(2, w / scales[i]);
        const int gh = std::max(2, h / scales[i]);
        cv::Mat small(gh, gw, CV_8UC3);
        rng.fill(small, cv::RNG::UNIFORM, cv::Scalar(20, 20, 20), cv::Scalar(235, 235, 235));
        cv::Mat big;
        cv::resize(small, big, cv::Size(w, h), 0.0, 0.0, cv::INTER_CUBIC);
        cv::Mat bigf;
        big.convertTo(bigf, CV_32FC3);
        acc += bigf * weights[i];
    }
    cv::Mat img;
    acc.convertTo(img, CV_8UC3);

    // Distinct high-contrast landmarks make descriptor matching decisive.
    for (int i = 0; i < 240; ++i) {
        const int x = rng.uniform(-20, w + 20);
        const int y = rng.uniform(-20, h + 20);
        const int a = rng.uniform(8, 58);
        const int b = rng.uniform(8, 58);
        const cv::Scalar col(rng.uniform(10, 245), rng.uniform(10, 245), rng.uniform(10, 245));
        switch (rng.uniform(0, 5)) {
            case 0:
                cv::rectangle(img, cv::Rect(x, y, a, b), col, cv::FILLED, cv::LINE_AA);
                break;
            case 1:
                cv::circle(img, cv::Point(x, y), std::max(4, a / 2), col, cv::FILLED, cv::LINE_AA);
                break;
            case 2:
                cv::line(img, cv::Point(x, y),
                         cv::Point(x + rng.uniform(-100, 100), y + rng.uniform(-100, 100)), col,
                         rng.uniform(1, 5), cv::LINE_AA);
                break;
            case 3: {
                std::vector<cv::Point> pts = {{x, y}, {x + a, y + b / 2}, {x + a / 3, y + b}};
                cv::fillConvexPoly(img, pts, col, cv::LINE_AA);
                break;
            }
            default:
                cv::rectangle(img, cv::Rect(x, y, a, b), col, 2, cv::LINE_AA);
                cv::line(img, cv::Point(x, y), cv::Point(x + a, y + b), col, 2, cv::LINE_AA);
                break;
        }
    }

    cv::Mat noise(h, w, CV_16SC3);
    rng.fill(noise, cv::RNG::NORMAL, cv::Scalar(0, 0, 0), cv::Scalar(9, 9, 9));
    cv::Mat img16;
    img.convertTo(img16, CV_16SC3);
    img16 += noise;
    img16.convertTo(img, CV_8UC3);
    return img;
}

// Static map-UI panel: header, icon, text-like rows and a variant badge.
void drawCue(cv::Mat& img, const cv::Rect& r, std::uint32_t seed, int variant = 0) {
    cv::RNG rng(seed);
    const cv::Scalar panel(55 + (variant * 37) % 70, 45 + (variant * 23) % 60, 35 + (variant * 51) % 70);
    cv::rectangle(img, r, panel, cv::FILLED);
    cv::rectangle(img, r, cv::Scalar(210, 220, 230), 2);

    const cv::Rect header(r.x + 4, r.y + 4, r.width - 8, 18);
    cv::rectangle(img, header, cv::Scalar(120, 82, 45), cv::FILLED);
    for (int i = 0; i < 5; ++i) {
        cv::rectangle(img, cv::Rect(r.x + 10 + i * 17, r.y + 9, 11, 8), cv::Scalar(230, 235, 240),
                      cv::FILLED);
    }

    cv::circle(img, cv::Point(r.x + 24, r.y + 45), 12, cv::Scalar(200, 160, 60), cv::FILLED, cv::LINE_AA);
    cv::circle(img, cv::Point(r.x + 24, r.y + 45), 6, cv::Scalar(55, 45, 35), cv::FILLED, cv::LINE_AA);

    for (int row = 0; row < 3; ++row) {
        const int y = r.y + 31 + row * 13;
        int x = r.x + 46;
        while (x < r.x + r.width - 10) {
            int len = rng.uniform(8, 28);
            len = std::min(len, r.x + r.width - 10 - x);
            if (len > 2) {
                cv::rectangle(img, cv::Rect(x, y, len, 5), cv::Scalar(220, 225, 230), cv::FILLED);
            }
            x += len + rng.uniform(4, 9);
        }
    }

    cv::rectangle(img, cv::Rect(r.x + r.width - 28, r.y + 8, 18, 14),
                  cv::Scalar(60, 180, 70 + (variant * 53) % 100), cv::FILLED);
}

void drawFlatCue(cv::Mat& img, const cv::Rect& r, const cv::Scalar& colour) {
    cv::rectangle(img, r, colour, cv::FILLED);
}

void addNoise(cv::Mat& bgr, double sigma, std::uint32_t seed) {
    if (sigma <= 0.0) return;
    cv::RNG rng(seed);
    cv::Mat noise(bgr.size(), CV_16SC3);
    rng.fill(noise, cv::RNG::NORMAL, cv::Scalar(0, 0, 0), cv::Scalar(sigma, sigma, sigma));
    cv::Mat tmp;
    bgr.convertTo(tmp, CV_16SC3);
    tmp += noise;
    tmp.convertTo(bgr, CV_8UC3);
}

struct QueryOptions {
    double gain = 1.0;
    double bias = 0.0;
    double noiseSigma = 0.0;
    std::uint32_t noiseSeed = 12345;
    std::vector<cv::Rect> occlusions;
    cv::Scalar occlusionColour = cv::Scalar(25, 25, 25);
};

cv::Mat renderQuery(const cv::Mat& terrain, double scale, double dx, double dy, std::uint32_t cueSeed,
                    int cueVariant = 0, const QueryOptions& opts = {}) {
    const cv::Mat M = (cv::Mat_<double>(2, 3) << scale, 0.0, dx, 0.0, scale, dy);
    cv::Mat q;
    cv::warpAffine(terrain, q, M, terrain.size(), cv::INTER_LINEAR, cv::BORDER_CONSTANT,
                   cv::Scalar(70, 80, 76));
    drawCue(q, kCueRect, cueSeed, cueVariant);
    for (const cv::Rect& r : opts.occlusions) cv::rectangle(q, r, opts.occlusionColour, cv::FILLED);
    if (opts.gain != 1.0 || opts.bias != 0.0) q.convertTo(q, -1, opts.gain, opts.bias);
    addNoise(q, opts.noiseSigma, opts.noiseSeed);
    return q;
}

cv::Mat toBgra(const cv::Mat& bgr) {
    cv::Mat bgra;
    cv::cvtColor(bgr, bgra, cv::COLOR_BGR2BGRA);
    return bgra;
}

// Reference: terrain with the static cue drawn on top.
cv::Mat makeReference(const cv::Mat& terrain, std::uint32_t cueSeed, int cueVariant = 0) {
    cv::Mat ref = terrain.clone();
    drawCue(ref, kCueRect, cueSeed, cueVariant);
    return ref;
}

// Sparse reference used for the spatial-coverage test: only one small patch
// carries terrain features.
cv::Mat makeSparseTerrain(std::uint32_t seed, const cv::Rect& patch) {
    cv::Mat img(kFrameH, kFrameW, CV_8UC3, cv::Scalar(96, 106, 100));
    const cv::Mat texture = makeTerrain(patch.width, patch.height, seed);
    texture.copyTo(img(patch));
    return img;
}

// ---------------------------------------------------------------------------
// Assertions
// ---------------------------------------------------------------------------

void expectMatch(const std::optional<Match>& m, const std::string& test, const std::string& island,
                 double scale, double dx, double dy, double scaleTol, double transTol) {
    const bool exists = m.has_value();
    const bool fieldsOk = exists && m->island == island && std::abs(m->scale - scale) <= scaleTol &&
                          std::abs(m->dx - dx) <= transTol && std::abs(m->dy - dy) <= transTol;
    const std::string detail = "expected island=" + island + " scale=" + std::to_string(scale) +
                               " dx=" + std::to_string(dx) + " dy=" + std::to_string(dy) +
                               "; got " + matchText(m);
    check(fieldsOk, test, detail);
}

void expectNoMatch(const std::optional<Match>& m, const std::string& test) {
    check(!m.has_value(), test, "got " + matchText(m));
}

// ---------------------------------------------------------------------------
// Tests
// ---------------------------------------------------------------------------

void testIdentity() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 101);
    Registration reg;
    reg.add("Tsushima", toBgra(makeReference(terrain, 0xA11CE, 0)), kCueRect);
    const cv::Mat query = toBgra(renderQuery(terrain, 1.0, 0.0, 0.0, 0xA11CE, 0));
    expectMatch(reg.locate(query), "identity", "Tsushima", 1.0, 0.0, 0.0, 0.002, 0.75);
}

void testPanZoomIn() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 202);
    Registration reg;
    reg.add("Iki", toBgra(makeReference(terrain, 0xBEEF, 0)), kCueRect);
    const double s = 1.25, dx = -70.0, dy = -110.0;
    const cv::Mat query = toBgra(renderQuery(terrain, s, dx, dy, 0xBEEF, 0));
    expectMatch(reg.locate(query), "pan + zoom in", "Iki", s, dx, dy, 0.01, 1.5);
}

void testZoomOut() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 303);
    Registration reg;
    reg.add("Seki", toBgra(makeReference(terrain, 0xCAFE, 1)), kCueRect);
    const double s = 0.75, dx = 90.0, dy = 100.0;
    const cv::Mat query = toBgra(renderQuery(terrain, s, dx, dy, 0xCAFE, 1));
    expectMatch(reg.locate(query), "zoom out", "Seki", s, dx, dy, 0.01, 1.5);
}

void testLargeZoomIn() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 404);
    Registration reg;
    reg.add("Kamiagata", toBgra(makeReference(terrain, 0xD00D, 0)), kCueRect);
    const double s = 1.6, dx = -225.0, dy = -190.0;
    const cv::Mat query = toBgra(renderQuery(terrain, s, dx, dy, 0xD00D, 0));
    expectMatch(reg.locate(query), "large zoom in", "Kamiagata", s, dx, dy, 0.015, 2.0);
}

void testLightingNoiseOcclusion() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 505);
    Registration reg;
    reg.add("Izuhara", toBgra(makeReference(terrain, 0x5151, 0)), kCueRect);

    const double s = 1.2, dx = -50.0, dy = -80.0;
    QueryOptions opts;
    opts.gain = 0.86;
    opts.bias = 18.0;
    opts.noiseSigma = 5.0;
    opts.noiseSeed = 777;
    opts.occlusions = {cv::Rect(430, 280, 64, 46), cv::Rect(180, 400, 38, 52)};
    const cv::Mat query = toBgra(renderQuery(terrain, s, dx, dy, 0x5151, 0, opts));
    expectMatch(reg.locate(query), "lighting + noise + terrain occlusion", "Izuhara", s, dx, dy, 0.012, 2.5);
}

void testMildBlur() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 555);
    Registration reg;
    reg.add("Blurred", toBgra(makeReference(terrain, 0x6161, 0)), kCueRect);

    const double s = 1.2, dx = -50.0, dy = -80.0;
    cv::Mat query = renderQuery(terrain, s, dx, dy, 0x6161, 0);
    cv::GaussianBlur(query, query, cv::Size(5, 5), 1.0); // blur terrain and static cue
    expectMatch(reg.locate(toBgra(query)), "mild blur tolerated", "Blurred", s, dx, dy, 0.012, 2.5);
}

void testCueRequired() {
    const cv::Mat terrainA = makeTerrain(kFrameW, kFrameH, 606);
    const cv::Mat terrainB = makeTerrain(kFrameW, kFrameH, 707);
    Registration reg;
    reg.add("A", toBgra(makeReference(terrainA, 0x1111, 0)), kCueRect);

    // Terrain is perfect, but the static UI cue was replaced.
    const cv::Mat wrongCue = toBgra(renderQuery(terrainA, 1.15, -60.0, -45.0, 0x9999, 1));
    expectNoMatch(reg.locate(wrongCue), "cue changed while terrain matches");

    // Cue is perfect, but the terrain belongs to another map.
    const cv::Mat wrongTerrain = toBgra(renderQuery(terrainB, 1.15, -60.0, -45.0, 0x1111, 0));
    expectNoMatch(reg.locate(wrongTerrain), "terrain changed while cue matches");

    // Sanity: both present.
    const cv::Mat good = toBgra(renderQuery(terrainA, 1.15, -60.0, -45.0, 0x1111, 0));
    expectMatch(reg.locate(good), "cue + terrain both present", "A", 1.15, -60.0, -45.0, 0.012, 1.5);
}

void testWrongIsland() {
    const cv::Mat terrainA = makeTerrain(kFrameW, kFrameH, 808);
    const cv::Mat terrainB = makeTerrain(kFrameW, kFrameH, 909);
    Registration reg;
    reg.add("A", toBgra(makeReference(terrainA, 0xAAAA, 0)), kCueRect);
    reg.add("B", toBgra(makeReference(terrainB, 0xBBBB, 1)), kCueRect);

    const double s = 1.1, dx = -40.0, dy = -30.0;
    expectMatch(reg.locate(toBgra(renderQuery(terrainB, s, dx, dy, 0xBBBB, 1))), "two islands: query B",
                "B", s, dx, dy, 0.012, 1.5);

    // Cue A with terrain B: neither island has both.
    expectNoMatch(reg.locate(toBgra(renderQuery(terrainB, s, dx, dy, 0xAAAA, 0))),
                  "mismatched cue/terrain across islands");
}

void testAmbiguousIslands() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 1010);
    Registration reg;
    // Identical map artwork and identical static cue under two island names.
    reg.add("North", toBgra(makeReference(terrain, 0x7777, 0)), kCueRect);
    reg.add("South", toBgra(makeReference(terrain, 0x7777, 0)), kCueRect);

    const cv::Mat query = toBgra(renderQuery(terrain, 1.1, -40.0, -30.0, 0x7777, 0));
    expectNoMatch(reg.locate(query), "ambiguous identical islands rejected");
}

void testSpatialCoverage() {
    const cv::Rect patch(310, 210, 180, 180);
    const cv::Mat sparse = makeSparseTerrain(1111, patch);
    Registration reg;
    reg.add("Cluster", toBgra(makeReference(sparse, 0x2222, 0)), kCueRect);

    // Correct transform, but every terrain feature comes from the one patch.
    const cv::Mat query = toBgra(renderQuery(sparse, 1.0, 35.0, 25.0, 0x2222, 0));
    expectNoMatch(reg.locate(query), "spatially clustered matches rejected");

    // Same scene with rich terrain everywhere must still work.
    const cv::Mat rich = makeTerrain(kFrameW, kFrameH, 1212);
    Registration richReg;
    richReg.add("Rich", toBgra(makeReference(rich, 0x2222, 0)), kCueRect);
    expectMatch(richReg.locate(toBgra(renderQuery(rich, 1.0, 35.0, 25.0, 0x2222, 0))),
                "distributed terrain accepted", "Rich", 1.0, 35.0, 25.0, 0.01, 1.5);
}

void testOneReferencePerIsland() {
    const cv::Mat terrainA = makeTerrain(kFrameW, kFrameH, 1313);
    const cv::Mat terrainB = makeTerrain(kFrameW, kFrameH, 1414);
    Registration reg;
    reg.add("Isle", toBgra(makeReference(terrainA, 0x3333, 0)), kCueRect);
    expectMatch(reg.locate(toBgra(renderQuery(terrainA, 1.1, -40.0, -30.0, 0x3333, 0))),
                "initial reference works", "Isle", 1.1, -40.0, -30.0, 0.012, 1.5);

    // Re-adding the island replaces its reference; the old map is gone.
    reg.add("Isle", toBgra(makeReference(terrainB, 0x3333, 0)), kCueRect);
    expectNoMatch(reg.locate(toBgra(renderQuery(terrainA, 1.1, -40.0, -30.0, 0x3333, 0))),
                  "replaced reference no longer matches old terrain");
    expectMatch(reg.locate(toBgra(renderQuery(terrainB, 1.1, -40.0, -30.0, 0x3333, 0))),
                "replacement reference matches new terrain", "Isle", 1.1, -40.0, -30.0, 0.012, 1.5);
}

void testFlatCue() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 1515);
    cv::Mat ref = terrain.clone();
    drawFlatCue(ref, kCueRect, cv::Scalar(35, 120, 210));
    Registration reg;
    reg.add("Flat", toBgra(ref), kCueRect);

    cv::Mat query = terrain.clone();
    drawFlatCue(query, kCueRect, cv::Scalar(35, 120, 210));
    expectMatch(reg.locate(toBgra(query)), "flat cue unchanged accepted", "Flat", 1.0, 0.0, 0.0, 0.002, 0.75);

    cv::Mat bad = terrain.clone();
    drawFlatCue(bad, kCueRect, cv::Scalar(210, 60, 35));
    expectNoMatch(reg.locate(toBgra(bad)), "flat cue colour change rejected");
}

void testPartialCueOverlay() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 1616);
    Registration reg;
    reg.add("Overlay", toBgra(makeReference(terrain, 0x4444, 0)), kCueRect);

    QueryOptions opts;
    // Small transient marker covers roughly 12% of the static cue.
    opts.occlusions = {cv::Rect(kCueRect.x + kCueRect.width - 44, kCueRect.y + 26, 36, 34)};
    opts.occlusionColour = cv::Scalar(240, 240, 240);
    const cv::Mat query = toBgra(renderQuery(terrain, 1.15, -60.0, -45.0, 0x4444, 0, opts));
    expectMatch(reg.locate(query), "small transient cue overlay tolerated", "Overlay", 1.15, -60.0, -45.0,
                0.012, 1.5);
}

void testInvalidInputs() {
    const cv::Mat terrainA = makeTerrain(kFrameW, kFrameH, 1717);
    const cv::Mat terrainB = makeTerrain(kFrameW, kFrameH, 1818);
    const cv::Mat refA = toBgra(makeReference(terrainA, 0x5555, 0));
    const cv::Mat queryA = toBgra(renderQuery(terrainA, 1.1, -40.0, -30.0, 0x5555, 0));

    Registration empty;
    expectNoMatch(empty.locate(queryA), "locate with no references");
    empty.add("", refA, kCueRect);
    empty.add("A", refA, cv::Rect(-5, 0, 50, 50));
    empty.add("A", refA, cv::Rect(0, 0, 0, 50));
    empty.add("A", refA, cv::Rect(0, 0, 4, 4));
    empty.add("A", refA, cv::Rect(kFrameW - 30, kFrameH - 30, 60, 60));
    empty.add("A", cv::Mat(), kCueRect);
    expectNoMatch(empty.locate(queryA), "invalid add calls ignored");

    Registration reg;
    reg.add("A", refA, kCueRect);
    // Invalid re-add must not erase the good reference.
    reg.add("A", toBgra(makeReference(terrainB, 0x5555, 0)), cv::Rect(-1, 0, 50, 50));
    expectMatch(reg.locate(queryA), "invalid re-add preserves existing reference", "A", 1.1, -40.0, -30.0,
                0.012, 1.5);

    expectNoMatch(reg.locate(cv::Mat()), "empty query rejected");
    expectNoMatch(reg.locate(cv::Mat::zeros(120, 160, CV_8UC4)), "wrong-size query rejected");
    cv::Mat badChannels(kFrameH, kFrameW, CV_8UC2, cv::Scalar(0, 0));
    expectNoMatch(reg.locate(badChannels), "unsupported channel layout rejected");
}

void testBgrAccepted() {
    const cv::Mat terrain = makeTerrain(kFrameW, kFrameH, 1919);
    cv::Mat ref = makeReference(terrain, 0x6666, 0);
    cv::Mat query = renderQuery(terrain, 1.05, -20.0, -15.0, 0x6666, 0);
    Registration reg;
    reg.add("Bgr", ref, kCueRect); // 3-channel input accepted as documented
    expectMatch(reg.locate(query), "3-channel BGR input accepted", "Bgr", 1.05, -20.0, -15.0, 0.012, 1.5);
}

} // namespace

int main() {
    testIdentity();
    testPanZoomIn();
    testZoomOut();
    testLargeZoomIn();
    testLightingNoiseOcclusion();
    testMildBlur();
    testCueRequired();
    testWrongIsland();
    testAmbiguousIslands();
    testSpatialCoverage();
    testOneReferencePerIsland();
    testFlatCue();
    testPartialCueOverlay();
    testInvalidInputs();
    testBgrAccepted();

    if (g_failures == 0) {
        std::cout << "All registration tests passed.\n";
        return 0;
    }
    std::cout << g_failures << " registration test(s) failed.\n";
    return 1;
}
