#include "core/catalog.hpp"
#include "core/tool.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <regex>

namespace nc {
namespace {
constexpr InsertShape kShapes[]{ // ISO 1832, table 1
    {'C', 80, "Rhombic", false}, {'D', 55, "Rhombic", false}, {'V', 35, "Rhombic", false}, {'E', 75, "Rhombic", false}, {'M', 86, "Rhombic", false},
    {'W', 80, "Trigon", false}, {'T', 60, "Triangular", false}, {'S', 90, "Square", false}, {'P', 108, "Pentagonal", false}, {'H', 120, "Hexagonal", false},
    {'O', 135, "Octagonal", false}, {'R', 0, "Round", false}, {'L', 90, "Rectangular", true}, {'A', 85, "Parallelogram", true}, {'B', 82, "Parallelogram", true}, {'K', 55, "Parallelogram", true}};
constexpr LetterValue kClearance[]{{'N', 0}, {'A', 3}, {'B', 5}, {'C', 7}, {'P', 11}, {'D', 15}, {'E', 20}, {'F', 25}, {'G', 30}};
constexpr CodeValue kThickness[]{{"01", 1.59}, {"T1", 1.98}, {"02", 2.38}, {"T2", 2.78}, {"03", 3.18}, {"T3", 3.97}, {"04", 4.76}, {"05", 5.56}, {"06", 6.35}, {"07", 7.94}, {"09", 9.52}, {"11", 11.11}, {"12", 12.70}};
constexpr CodeValue kNose[]{{"00", 0.0}, {"01", 0.1}, {"02", 0.2}, {"04", 0.4}, {"05", 0.5}, {"08", 0.8}, {"12", 1.2}, {"16", 1.6}, {"20", 2.0}, {"24", 2.4}, {"28", 2.8}, {"32", 3.2}};
struct SizeRow { double ic; const char *c, *d, *s, *t, *r, *v, *w; };
constexpr SizeRow kSizes[]{
    {3.97, "03", "04", "03", "06", "03", nullptr, "02"}, {4.76, "04", "05", "04", "08", "04", "08", nullptr}, {5.56, "05", "06", "05", "09", "05", "09", "03"},
    {6.35, "06", "07", "06", "11", "06", "11", "04"}, {7.94, "08", "09", "07", "13", "07", "13", "05"}, {8, nullptr, nullptr, nullptr, nullptr, "08", nullptr, nullptr},
    {9.525, "09", "11", "09", "16", "09", "16", "06"}, {10, nullptr, nullptr, nullptr, nullptr, "10", nullptr, nullptr}, {12, nullptr, nullptr, nullptr, nullptr, "12", nullptr, nullptr},
    {12.7, "12", "15", "12", "22", nullptr, "22", "08"}, {15.875, "16", "19", "15", "27", "15", "27", "10"}, {16, nullptr, nullptr, nullptr, nullptr, "16", nullptr, nullptr},
    {19.05, "19", "23", "19", "33", "19", "33", "13"}, {20, nullptr, nullptr, nullptr, nullptr, "20", nullptr, nullptr}, {25, nullptr, nullptr, nullptr, nullptr, "25", nullptr, nullptr},
    {25.4, "25", "31", "25", "44", nullptr, "44", "17"}, {32, nullptr, nullptr, nullptr, nullptr, "32", nullptr, nullptr}};
constexpr CodeValue kPolygonSizes[]{{"03", 6.35}, {"04", 7.94}, {"05", 9.525}, {"06", 12.7}, {"07", 12.7}, {"09", 15.875}, {"11", 19.05}};
constexpr CodeValue kLongSizes[]{{"11", 6.35}, {"16", 9.525}, {"22", 12.7}, {"27", 15.875}};
constexpr HolderStyle kStyles[]{ // ISO 5608, table 3
    {'A', 90, false, true}, {'B', 75, false, true}, {'C', 90, true, true}, {'D', 45, false, true}, {'E', 60, false, true}, {'F', 90, true, false},
    {'G', 90, false, false}, {'H', 107.5, false, false}, {'J', 93, false, false}, {'K', 75, true, false}, {'L', 95, false, false}, {'M', 50, false, true},
    {'N', 63, false, true}, {'P', 117.5, false, false}, {'R', 75, false, false}, {'S', 45, false, false}, {'T', 60, false, false}, {'U', 93, true, false},
    {'V', 72.5, false, true}, {'W', 60, true, false}, {'Y', 85, true, false}};
constexpr std::array<ThreadShape, kThreadForms> kForms{{
    {"Metric ISO 60°", "ISO", 30, 30, 0, false, 60}, {"Unified UN 60°", "UN", 30, 30, 0, true, 60}, {"MJ / UNJ 60°", "MJ", 30, 30, 0, false, 60},
    {"Whitworth / BSP (G) 55°", "W", 27.5, 27.5, 0, true, 55}, {"BSPT (R) 55°, taper 1:16", "BSPT", 27.5, 27.5, 1.0 / 32, true, 55}, {"NPT 60°, taper 1:16", "NPT", 30, 30, 1.0 / 32, true, 60},
    {"Trapezoidal TR 30°", "TR", 15, 15, 0, false, 30}, {"ACME 29°", "ACME", 14.5, 14.5, 0, true, 29}, {"Stub ACME 29°", "STACME", 14.5, 14.5, 0, true, 29},
    {"Round DIN 405 30°", "RD", 15, 15, 0, true, 30}, {"Metric buttress 3°/30°", "SAGE", 30, 3, 0, false, 0}, {"American buttress 7°/45°", "ABUT", 45, 7, 0, true, 0},
    {"British buttress 7°/45°", "BBUT", 45, 7, 0, true, 0}}};
constexpr ThreadInsertSize kThreadInserts[]{{"11", 6.35}, {"16", 9.525}, {"22", 12.7}, {"27", 15.875}};
constexpr PartialProfile kPartial[]{{"A", 0.5, 1.5, 0.9, 0.05, 0.05, 0.05}, {"G", 1.75, 3.0, 1.7, 0.27, 0.16, 0.21}, {"AG", 0.5, 3.0, 1.7, 0.08, 0.05, 0.07},
                              {"N", 3.5, 5.0, 2.5, 0.53, 0.30, 0.43}, {"Q", 5.5, 6.0, 3.1, 0.64, 0.30, 0.60}};

double interpolate(std::span<const std::pair<double, double>> t, double x) {
    if (x <= t.front().first) return t.front().second;
    for (std::size_t i = 1; i < t.size(); ++i)
        if (x <= t[i].first) return std::lerp(t[i - 1].second, t[i].second, (x - t[i - 1].first) / (t[i].first - t[i - 1].first));
    return t.back().second * x / t.back().first;
}
// From the crest line to the point where the two flanks would meet.
double apexDepth(ThreadForm f, double p, bool inside) {
    switch (f) {
    case ThreadForm::Whitworth: case ThreadForm::PipeTaper: return 0.96049 * 5.0 / 6.0 * p;
    case ThreadForm::Npt: return (0.866025 - 0.033) * p;
    case ThreadForm::Round: return 0.5 * p + 0.22104 * p * (1.0 / std::sin(radians(15)) - 1.0);
    case ThreadForm::Metric: case ThreadForm::Unified: case ThreadForm::MetricJ: return (inside ? 0.75 : 0.875) * 0.866025 * p;
    default: return 0;
    }
}
std::string trimmed(double v) {
    char b[32];
    std::snprintf(b, sizeof b, "%.3f", v);
    std::string s = b;
    for (char& c : s) if (c == ',') c = '.';
    while (s.ends_with('0')) s.pop_back();
    if (s.ends_with('.')) s.pop_back();
    return s;
}
std::vector<std::string> words(std::string_view code) { // letters and numbers apart
    std::vector<std::string> out;
    int last = 0;
    for (char ch : code) {
        if (ch == ',') ch = '.';
        const auto c = static_cast<unsigned char>(ch);
        const int kind = std::isalpha(c) ? 1 : std::isdigit(c) || ch == '.' ? 2 : 0;
        if (kind && kind != last) out.emplace_back();
        if (kind) out.back() += static_cast<char>(std::toupper(c));
        last = kind;
    }
    return out;
}
double value(const std::string& s) { // independent of the language of the computer
    double v = 0, scale = 0;
    for (const char c : s) { if (c == '.') scale = 1; else { v = v * 10 + (c - '0'); scale *= 10; } }
    return scale > 0 ? v / scale : v;
}
bool applyThreadCode(Tool& t, const std::vector<std::string>& w) {
    // 16 ER AG 60 or 16 ER 1.5 ISO, also ER 16 ... and ERM.
    if (w.size() < 3) return false;
    const auto side = [](const std::string& s) { return s == "ER" || s == "ERM" || s == "EN" || s == "IR" || s == "IRM" || s == "IN"; };
    const std::size_t at = side(w[0]) ? 0 : side(w[1]) ? 1 : 9;
    if (at == 9) return false;
    const auto size = std::ranges::find(kThreadInserts, w[1 - at], [](const auto& s) { return std::string(s.code); });
    if (size == std::end(kThreadInserts)) return false;
    Tool n = t;
    n.kind = w[at][0] == 'I' ? ToolKind::ThreadInside : ToolKind::Thread;
    n.inscribed = size->inscribed;
    if (w.size() < 4) return false;
    if (const auto p = std::ranges::find(kPartial, w[2], [](const auto& q) { return std::string(q.letters); }); p != std::end(kPartial) && (w[3] == "60" || w[3] == "55")) {
        n.threadForm = w[3] == "60" ? ThreadForm::Metric : ThreadForm::Whitworth;
        n.fullProfile = false;
        n.pitchMin = p->pitchMin;
        n.pitchMax = p->pitchMax;
    } else {
        const auto f = std::ranges::find(kForms, w[3], [](const auto& q) { return std::string(q.code); });
        const double pitch = value(w[2]);
        if (f == kForms.end() || pitch <= 0) return false;
        n.threadForm = static_cast<ThreadForm>(f - kForms.begin());
        n.fullProfile = true;
        n.pitchMin = n.pitchMax = f->inch ? 25.4 / pitch : pitch;
    }
    fitThreadInsert(n);
    t = n;
    return true;
}
} // namespace

std::span<const InsertShape> insertShapes() { return kShapes; }
const InsertShape* insertShape(std::string_view l) {
    if (l.size() != 1) return nullptr;
    const auto i = std::ranges::find(kShapes, l[0], &InsertShape::letter);
    return i == std::end(kShapes) ? nullptr : &*i;
}
std::span<const LetterValue> clearanceAngles() { return kClearance; }
std::span<const CodeValue> insertThicknesses() { return kThickness; }
std::span<const CodeValue> noseRadii() { return kNose; }
std::vector<CodeValue> insertSizes(char shape) {
    std::vector<CodeValue> out;
    switch (shape) {
    case 'L': case 'A': case 'B': case 'K': return {std::begin(kLongSizes), std::end(kLongSizes)};
    case 'H': case 'O': case 'P': return {std::begin(kPolygonSizes), std::end(kPolygonSizes)};
    default: break;
    }
    for (const SizeRow& r : kSizes) {
        const char* c = shape == 'D' ? r.d : shape == 'S' ? r.s : shape == 'T' ? r.t : shape == 'R' ? r.r : shape == 'V' ? r.v : shape == 'W' ? r.w : r.c;
        if (c) out.push_back({c, r.ic});
    }
    return out;
}
std::span<const HolderStyle> holderStyles() { return kStyles; }
double leadAngleOf(const HolderStyle& h, double tip) { return h.endCutting ? 270.0 - tip - h.angle : h.angle; }
double cornerOf(const HolderStyle& h, const InsertShape& s) { return s.letter == 'C' && h.angle == 75.0 ? 180.0 - s.angle : s.angle; }
void setHolderStyle(Tool& t, char letter) {
    const auto h = std::ranges::find(kStyles, letter, &HolderStyle::letter);
    if (h == std::end(kStyles)) return;
    if (const InsertShape* s = insertShape(t.insert); s && s->letter != 'R') t.tipAngle = cornerOf(*h, *s);
    t.style = std::string(1, letter);
    t.leadAngle = leadAngleOf(*h, t.tipAngle);
}

const ThreadShape& threadShape(ThreadForm f) { return kForms[static_cast<std::size_t>(f)]; }

ThreadTooth threadTooth(ThreadForm f, double p, bool inside) {
    const ThreadShape& s = threadShape(f);
    const double both = std::tan(radians(s.lead)) + std::tan(radians(s.trail));
    const auto rounded = [&](double depth) { return ThreadTooth{depth, (apexDepth(f, p, inside) - depth) / (1.0 / std::sin(radians(s.lead)) - 1.0), 0}; };
    const auto flat = [&](double depth, double root) { return ThreadTooth{depth, 0, root}; };
    switch (f) {
    case ThreadForm::Metric: case ThreadForm::Unified: return rounded((inside ? 0.57733 : 0.61343) * p);
    case ThreadForm::MetricJ: return rounded((inside ? 0.57733 : 0.57735) * p);
    case ThreadForm::Whitworth: case ThreadForm::PipeTaper: return rounded(0.64033 * p);
    case ThreadForm::Npt: return rounded(0.75 * p);
    case ThreadForm::Round: return rounded(0.5 * p);
    case ThreadForm::Trapezoidal: { const double gap = p <= 1.5 ? 0.15 : p <= 5 ? 0.25 : p <= 12 ? 0.5 : 1.0; return flat(0.5 * p + gap, 0.366 * p - gap * both); }
    case ThreadForm::Acme: { const double gap = p < 2.2 ? 0.13 : 0.25; return flat(0.5 * p + gap, 0.3707 * p - gap * both); }
    case ThreadForm::StubAcme: { const double gap = p < 2.2 ? 0.13 : 0.25; return flat(0.3 * p + gap, 0.4224 * p - gap * both); }
    case ThreadForm::ButtressMetric: { const double d = (inside ? 0.75 : 0.86777) * p; return flat(d, p - 0.26384 * p - d * both); }
    case ThreadForm::ButtressAmerican: { const double d = 0.6627 * p; return flat(d, p - 0.16316 * p - d * both); }
    case ThreadForm::ButtressBritish: { const double d = 0.5058 * p; return flat(d, p - 0.2754 * p - d * both); }
    }
    return {};
}

double threadDepthFor(ThreadForm f, double pitch, bool inside, const Tool& tool) {
    const ThreadTooth full = threadTooth(f, pitch, inside);
    if (full.flat > 0 || tool.fullProfile || !tool.threading()) return full.depth;
    const double nose = std::min(tool.noseRadius, full.radius); // a larger nose must not cut the flanks away
    return apexDepth(f, pitch, inside) - nose * (1.0 / std::sin(radians(threadShape(f).lead)) - 1.0);
}
double firstCutFor(double pitch, double depth, double allowance) {
    static constexpr std::array<std::pair<double, double>, 12> passes{{{0.5, 5}, {0.75, 5.5}, {1, 6}, {1.25, 7}, {1.5, 8}, {2, 9}, {2.5, 11}, {3, 12}, {3.5, 14}, {5, 16}, {6, 17}, {8, 20}}};
    const double n = std::min(24.0, interpolate(passes, pitch));
    return std::max(0.05, (depth - allowance) / std::sqrt(std::max(1.0, n - 1.0)));
}

const std::vector<ThreadSize>& threadSizes() {
    static const std::vector<ThreadSize> all = [] {
        std::vector<ThreadSize> v;
        for (const auto& [d, p] : std::initializer_list<std::pair<double, double>>{{3, .5}, {4, .7}, {5, .8}, {6, 1}, {7, 1}, {8, 1.25}, {10, 1.5}, {12, 1.75}, {14, 2}, {16, 2}, {18, 2.5}, {20, 2.5}, {22, 2.5},
                 {24, 3}, {27, 3}, {30, 3.5}, {33, 3.5}, {36, 4}, {39, 4}, {42, 4.5}, {45, 4.5}, {48, 5}, {52, 5}, {56, 5.5}, {60, 5.5}, {64, 6}})
            v.push_back({"M" + trimmed(d), ThreadForm::Metric, d, p});
        for (const auto& [d, p] : std::initializer_list<std::pair<double, double>>{{8, 1}, {10, 1}, {10, 1.25}, {12, 1}, {12, 1.25}, {12, 1.5}, {14, 1.5}, {16, 1.5}, {18, 1.5}, {20, 1.5}, {20, 2}, {22, 1.5}, {24, 1.5}, {24, 2}, {25, 1.5}, {27, 2},
                 {30, 1.5}, {30, 2}, {32, 1.5}, {33, 2}, {35, 1.5}, {36, 2}, {36, 3}, {39, 3}, {40, 1.5}, {42, 2}, {42, 3}, {45, 1.5}, {45, 3}, {48, 2}, {48, 3}, {50, 1.5}, {50, 2}, {52, 2}, {52, 3}, {55, 2}, {56, 4}, {60, 2}, {60, 4},
                 {64, 4}, {65, 2}, {70, 2}, {72, 4}, {75, 2}, {80, 2}, {80, 4}, {85, 2}, {90, 2}, {90, 4}, {100, 2}, {100, 4}, {110, 2}, {120, 2}, {125, 4}, {140, 4}, {160, 4}, {180, 4}, {200, 4}})
            v.push_back({"M" + trimmed(d) + "x" + trimmed(p), ThreadForm::Metric, d, p});
        struct Inch { const char* size; double major, tpi; };
        constexpr Inch pipe[]{{"1/8", 9.728, 28}, {"1/4", 13.157, 19}, {"3/8", 16.662, 19}, {"1/2", 20.955, 14}, {"5/8", 22.911, 14}, {"3/4", 26.441, 14}, {"7/8", 30.201, 14}, {"1", 33.249, 11}, {"1 1/8", 37.897, 11},
                                  {"1 1/4", 41.910, 11}, {"1 1/2", 47.803, 11}, {"1 3/4", 53.746, 11}, {"2", 59.614, 11}, {"2 1/2", 75.184, 11}, {"3", 87.884, 11}, {"4", 113.030, 11}};
        for (const Inch& i : pipe) v.push_back({std::string("G") + i.size, ThreadForm::Whitworth, i.major, 25.4 / i.tpi});
        for (const Inch& i : pipe) if (std::string_view(i.size) != "5/8" && std::string_view(i.size) != "7/8" && std::string_view(i.size) != "1 1/8" && std::string_view(i.size) != "1 3/4") v.push_back({std::string("R") + i.size, ThreadForm::PipeTaper, i.major, 25.4 / i.tpi});
        for (const Inch& i : {Inch{"1/8", 10.287, 27}, {"1/4", 13.716, 18}, {"3/8", 17.145, 18}, {"1/2", 21.336, 14}, {"3/4", 26.670, 14}, {"1", 33.401, 11.5}, {"1 1/4", 42.164, 11.5}, {"1 1/2", 48.260, 11.5}, {"2", 60.325, 11.5}, {"2 1/2", 73.025, 8}, {"3", 88.9, 8}, {"4", 114.3, 8}})
            v.push_back({std::string("NPT ") + i.size, ThreadForm::Npt, i.major, 25.4 / i.tpi});
        struct Un { const char* size; double inch, coarse, fine; };
        for (const Un& u : {Un{"1/4", .25, 20, 28}, {"5/16", .3125, 18, 24}, {"3/8", .375, 16, 24}, {"7/16", .4375, 14, 20}, {"1/2", .5, 13, 20}, {"9/16", .5625, 12, 18}, {"5/8", .625, 11, 18}, {"3/4", .75, 10, 16}, {"7/8", .875, 9, 14}, {"1", 1, 8, 12},
                             {"1 1/8", 1.125, 7, 12}, {"1 1/4", 1.25, 7, 12}, {"1 3/8", 1.375, 6, 12}, {"1 1/2", 1.5, 6, 12}, {"1 3/4", 1.75, 5, 0}, {"2", 2, 4.5, 0}, {"2 1/2", 2.5, 4, 0}, {"3", 3, 4, 0}}) {
            v.push_back({std::string(u.size) + "-" + trimmed(u.coarse) + " UNC", ThreadForm::Unified, u.inch * 25.4, 25.4 / u.coarse});
            if (u.fine > 0) v.push_back({std::string(u.size) + "-" + trimmed(u.fine) + " UNF", ThreadForm::Unified, u.inch * 25.4, 25.4 / u.fine});
        }
        for (const auto& [d, p] : std::initializer_list<std::pair<double, double>>{{8, 1.5}, {10, 2}, {12, 3}, {14, 3}, {16, 4}, {18, 4}, {20, 4}, {22, 5}, {24, 5}, {26, 5}, {28, 5}, {30, 6}, {32, 6}, {36, 6}, {40, 7}, {44, 7}, {48, 8}, {50, 8}, {52, 8}, {60, 9}, {70, 10}, {80, 10}, {90, 12}, {100, 12}})
            v.push_back({"Tr" + trimmed(d) + "x" + trimmed(p), ThreadForm::Trapezoidal, d, p});
        return v;
    }();
    return all;
}
double threadDiameterOf(const ThreadSize& s, bool inside) {
    if (!inside) return s.major;
    const double height = s.form == ThreadForm::Trapezoidal ? 0.5 : s.form == ThreadForm::Whitworth || s.form == ThreadForm::PipeTaper ? 0.64033 : s.form == ThreadForm::Npt ? 0.75 : 0.541266;
    return s.major - 2.0 * height * s.pitch;
}

std::span<const ThreadInsertSize> threadInsertSizes() { return kThreadInserts; }
std::span<const PartialProfile> partialProfiles() { return kPartial; }

void fitThreadInsert(Tool& t) {
    static constexpr std::array<std::pair<double, double>, 12> sharp{{{0.35, 0.4}, {0.5, 0.6}, {1, 0.7}, {1.25, 0.9}, {1.5, 1.0}, {1.75, 1.2}, {2, 1.3}, {2.5, 1.5}, {3, 1.6}, {3.5, 2.3}, {5, 2.5}, {6, 2.9}}};
    static constexpr std::array<std::pair<double, double>, 6> trapezoid{{{1.5, 1.1}, {2, 1.3}, {3, 1.5}, {4, 1.9}, {5, 2.5}, {6, 2.7}}};
    static constexpr std::array<std::pair<double, double>, 4> buttress{{{1.27, 1.4}, {2, 2.1}, {3, 2.6}, {4, 3.2}}};
    if (!t.threading()) return;
    const ThreadShape& s = threadShape(t.threadForm);
    const bool in = t.kind == ToolKind::ThreadInside;
    t.tipAngle = s.lead + s.trail;
    t.leadAngle = 90.0 - s.trail;
    t.edgeLength = t.inscribed * std::numbers::sqrt3;
    const ThreadTooth tooth = threadTooth(t.threadForm, t.pitchMax, in);
    t.tipFlat = tooth.flat;
    if (t.fullProfile) {
        t.noseRadius = tooth.radius;
        t.edgeOffset = interpolate(tooth.flat > 0 ? (s.lead != s.trail ? std::span<const std::pair<double, double>>(buttress) : trapezoid) : std::span<const std::pair<double, double>>(sharp), t.pitchMax);
    } else {
        for (const PartialProfile& p : kPartial)
            if (std::abs(p.pitchMin - t.pitchMin) < 1e-6 && std::abs(p.pitchMax - t.pitchMax) < 1e-6) { t.edgeOffset = p.edge; t.noseRadius = s.lead < 29 ? p.r55 : in ? p.r60in : p.r60out; }
    }
    // The tooth reaches a little past the deepest thread it is made for.
    t.toothHeight = threadDepthFor(t.threadForm, t.pitchMax, in, t) + 0.15 + 0.05 * t.pitchMax;
}

namespace {
// The numbers of an inch code: the inscribed circle in eighths, the thickness in sixteenths and the nose in 64ths.
// It names the same inserts as the metric code, so 432 is 120408. Empty when it is not such a code.
std::string metricNumbers(char shape, std::string_view inch) {
    static const std::regex form(R"(([1-9](?:\.[258])?)([1-9](?:\.[2-8])?)(\.5|[0-8]))");
    std::match_results<std::string_view::const_iterator> m;
    if (!std::regex_match(inch.begin(), inch.end(), m, form)) return {};
    const auto closest = [](std::span<const CodeValue> list, double v) -> std::string { const CodeValue* best = nullptr; for (const CodeValue& c : list) if (std::abs(c.value - v) < (best ? std::abs(best->value - v) : 0.12)) best = &c; return best ? best->code : ""; };
    const std::string size = closest(insertSizes(shape), std::stod(m[1]) * 25.4 / 8), thick = closest(kThickness, std::stod(m[2]) * 25.4 / 16);
    const std::string nose = shape == 'R' ? "M0" : closest(kNose, m[3] == "0" ? 0.1 : std::stod(m[3]) * 0.4);
    return size.empty() || thick.empty() || nose.empty() ? std::string() : size + thick + nose;
}
std::string inchNumbers(const Tool& t) {
    const auto part = [](double v) { // whole, or with the one decimal these codes use
        const double r = std::floor(v * 10 + 0.5) / 10;
        std::string s = trimmed(r);
        return s;
    };
    const double size = t.inscribed / 25.4 * 8, thick = t.thickness / 25.4 * 16, nose = t.noseRadius / 0.4;
    if (std::abs(size * 2 - std::round(size * 2)) > 0.02 && std::abs(size * 4 - std::round(size * 4)) > 0.02) return {};
    const bool round = t.insert == "R", sharp = std::abs(t.noseRadius - 0.1) < 0.01, half = std::abs(nose - 0.5) < 0.01;
    if (!round && !sharp && !half && std::abs(nose - std::round(nose)) > 0.01) return {};
    return part(size) + part(thick) + (round || sharp ? "0" : half ? ".5" : std::to_string(static_cast<int>(std::round(nose))));
}
} // namespace

bool applyInsertCode(Tool& t, std::string_view code) {
    const auto w = words(code);
    if (applyThreadCode(t, w)) return true;
    // Shape, clearance, tolerance and type; then size, thickness and nose. "T3" splits the numbers.
    std::string all;
    for (const char c : code) if (std::isalnum(static_cast<unsigned char>(c))) all += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    if (std::string shown; all.size() >= 7 && all.size() < 10 && insertShape(all.substr(0, 1))) {
        for (const char c : code) if (std::isalnum(static_cast<unsigned char>(c)) || c == '.') shown += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (const std::string metric = metricNumbers(all[0], std::string_view(shown).substr(4)); !metric.empty()) all = all.substr(0, 4) + metric;
    }
    if (all.size() < 10 || t.threading() || t.groove() || t.kind == ToolKind::Drill) return false;
    const InsertShape* shape = insertShape(all.substr(0, 1));
    const auto clear = std::ranges::find(kClearance, all[1], &LetterValue::letter);
    if (!shape || clear == std::end(kClearance) || !std::isalpha(static_cast<unsigned char>(all[2])) || !std::isalpha(static_cast<unsigned char>(all[3]))) return false;
    const auto sizes = insertSizes(shape->letter);
    const auto size = std::ranges::find(sizes, all.substr(4, 2), [](const CodeValue& v) { return std::string(v.code); });
    const auto thick = std::ranges::find(kThickness, all.substr(6, 2), [](const CodeValue& v) { return std::string(v.code); });
    const std::string nose = all.substr(8, 2);
    const auto r = std::ranges::find(kNose, nose, [](const CodeValue& v) { return std::string(v.code); });
    double ic = 0;
    if (size != sizes.end()) ic = size->value;
    else if (shape->letter == 'R' && all.substr(4, 2) == "12") ic = 12.0;
    if (ic <= 0 || thick == std::end(kThickness) || (r == std::end(kNose) && nose != "M0")) return false;
    t.insert = std::string(1, shape->letter);
    t.insertType = all.substr(1, 3);
    t.inscribed = shape->letter == 'R' && nose == "00" && ic == 12.0 ? 12.7 : ic;
    t.thickness = thick->value;
    t.clearanceAngle = clear->value;
    t.noseRadius = shape->letter == 'R' ? t.inscribed / 2.0 : r->value;
    if (shape->letter != 'R') t.tipAngle = shape->angle;
    t.edgeLength = t.cornerLength();
    return true;
}

std::string insertCode(const Tool& t) {
    if (t.threading()) {
        const auto size = std::ranges::min_element(kThreadInserts, {}, [&](const auto& s) { return std::abs(s.inscribed - t.inscribed); });
        std::string out = std::string(size->code) + (t.kind == ToolKind::ThreadInside ? "IR " : "ER ");
        if (t.fullProfile) return out + trimmed(threadShape(t.threadForm).inch ? 25.4 / t.pitchMax : t.pitchMax) + " " + threadShape(t.threadForm).code;
        for (const PartialProfile& p : kPartial)
            if (std::abs(p.pitchMin - t.pitchMin) < 1e-6 && std::abs(p.pitchMax - t.pitchMax) < 1e-6) return out + p.letters + (threadShape(t.threadForm).lead < 29 ? "55" : "60");
        return {};
    }
    const InsertShape* shape = insertShape(t.insert);
    if (!shape) return {};
    if (t.inch) if (const std::string inch = inchNumbers(t); !inch.empty()) return t.insert + t.insertType + " " + inch;
    const auto nearest = [](std::span<const CodeValue> list, double v) -> std::string {
        const CodeValue* best = nullptr;
        for (const CodeValue& c : list) if (!best || std::abs(c.value - v) < std::abs(best->value - v)) best = &c;
        return best && std::abs(best->value - v) < 0.06 ? best->code : "";
    };
    const std::vector<CodeValue> sizes = insertSizes(shape->letter);
    const std::string size = shape->letter == 'R' && std::abs(t.inscribed - 12.7) < 0.01 ? "12" : nearest(sizes, t.inscribed);
    const std::string thick = nearest(kThickness, t.thickness);
    const std::string nose = shape->letter == 'R' ? std::abs(t.inscribed - 12.7) < 0.01 ? "00" : "M0" : nearest(kNose, t.noseRadius);
    if (size.empty() || thick.empty() || nose.empty()) return {};
    return t.insert + t.insertType + " " + size + thick + nose;
}

// ---- Centre drills. The pilot length has a range in the standards; this is the middle of it, and so is the radius of form R.
namespace {
constexpr CentreDrillSize kCentres[]{ // form, pilot, body, pilot length, chamfer, radius, mouth
    {'A', 0.5, 3.15, 0.9, 0, 0, 1.06}, {'A', 0.63, 3.15, 1.05, 0, 0, 1.32}, {'A', 0.8, 3.15, 1.3, 0, 0, 1.7}, {'A', 1, 3.15, 1.6, 0, 0, 2.12},
    {'A', 1.25, 3.15, 1.9, 0, 0, 2.65}, {'A', 1.6, 4, 2.4, 0, 0, 3.35}, {'A', 2, 5, 2.9, 0, 0, 4.25}, {'A', 2.5, 6.3, 3.6, 0, 0, 5.3},
    {'A', 3.15, 8, 4.4, 0, 0, 6.7}, {'A', 4, 10, 5.6, 0, 0, 8.5}, {'A', 5, 12.5, 6.9, 0, 0, 10.6}, {'A', 6.3, 16, 8.6, 0, 0, 13.2},
    {'A', 8, 20, 10.8, 0, 0, 17}, {'A', 10, 25, 13.5, 0, 0, 21.2}, {'B', 1, 4, 1.6, 2.12, 0, 3.15}, {'B', 1.25, 5, 1.9, 2.65, 0, 4},
    {'B', 1.6, 6.3, 2.4, 3.35, 0, 5}, {'B', 2, 8, 2.9, 4.25, 0, 6.3}, {'B', 2.5, 10, 3.6, 5.3, 0, 8}, {'B', 3.15, 11.2, 4.4, 6.7, 0, 10},
    {'B', 4, 14, 5.6, 8.5, 0, 12.5}, {'B', 5, 18, 6.9, 10.6, 0, 16}, {'B', 6.3, 20, 8.6, 13.2, 0, 18}, {'B', 8, 25, 10.8, 17, 0, 22.4},
    {'B', 10, 31.5, 13.5, 21.2, 0, 28}, {'R', 1, 3.15, 3, 0, 2.825, 2.12}, {'R', 1.25, 3.15, 3.35, 0, 3.575, 2.65}, {'R', 1.6, 4, 4.25, 0, 4.5, 3.35},
    {'R', 2, 5, 5.3, 0, 5.65, 4.25}, {'R', 2.5, 6.3, 6.7, 0, 7.15, 5.3}, {'R', 3.15, 8, 8.5, 0, 9.0, 6.7}, {'R', 4, 10, 10.6, 0, 11.25, 8.5},
    {'R', 5, 12.5, 13.2, 0, 14.25, 10.6}, {'R', 6.3, 16, 17, 0, 18.0, 13.2}, {'R', 8, 20, 21.2, 0, 22.5, 17}, {'R', 10, 25, 26.5, 0, 28.25, 21.2}};
} // namespace
std::vector<CentreDrillSize> centreDrillSizes(char form) {
    std::vector<CentreDrillSize> out;
    for (const CentreDrillSize& c : kCentres) if (c.form == form) out.push_back(c);
    return out;
}
bool setCentreDrill(Tool& t, char form, double pilot) {
    for (const CentreDrillSize& c : kCentres) {
        if (c.form != form || std::abs(c.pilot - pilot) > 1e-6) continue;
        t.kind = ToolKind::Drill;
        t.centre = std::string(1, form);
        t.diameter = c.pilot; t.bodyDiameter = c.body; t.pilotLength = c.length; t.chamferDiameter = c.chamfer; t.flareRadius = c.radius;
        t.noseRadius = 0;
        t.pointAngle = 120;
        t.edgeLength = std::ceil(std::max(3 * c.body, t.centreProfile().back().z + c.body)); // how far it reaches out of its holder; typical
        return true;
    }
    return false;
}
double centreMouthOf(const Tool& t) {
    for (const CentreDrillSize& c : kCentres) if (t.centre == std::string(1, c.form) && std::abs(c.pilot - t.diameter) < 1e-6 && c.mouth <= t.bodyDiameter) return c.mouth;
    return std::min(2.12 * t.diameter, t.bodyDiameter);
}

} // namespace nc
