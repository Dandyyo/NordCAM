#include "core/post.hpp"
#include "core/milling.hpp"
#include <format>
#include <algorithm>
#include <clocale>
#include <locale.h>
#include <cstdlib>
#include <lua.hpp>
#include <memory>

namespace nc {
namespace {

constexpr std::size_t kMemoryLimit = 512u * 1024u * 1024u;
constexpr int kHookInterval = 1'000'000;
constexpr int kMaxHooks = 600; // about 600 million instructions, a second or two

struct Limits_ { std::size_t used{0}; int hooks{0}; };

// The only place in the core that handles raw memory: Lua's C allocator contract.
void* allocate(void* ud, void* ptr, std::size_t oldSize, std::size_t newSize) {
    auto& l = *static_cast<Limits_*>(ud);
    const std::size_t old = ptr ? oldSize : 0;
    if (newSize == 0) { std::free(ptr); l.used -= old; return nullptr; }
    if (l.used - old + newSize > kMemoryLimit) return nullptr;
    void* p = std::realloc(ptr, newSize);
    if (p) l.used = l.used - old + newSize;
    return p;
}
void hook(lua_State* L, lua_Debug*) {
    void* ud = nullptr;
    lua_getallocf(L, &ud);
    if (++static_cast<Limits_*>(ud)->hooks > kMaxHooks) luaL_error(L, "the post processor ran for too long");
}

struct Closer { void operator()(lua_State* L) const { lua_close(L); } };
using State = std::unique_ptr<lua_State, Closer>;

const char* const kPrelude =
#include "core/post_prelude.inc"
    ;

void set(lua_State* L, const char* k, double v) { lua_pushnumber(L, v); lua_setfield(L, -2, k); }
void set(lua_State* L, const char* k, int v) { lua_pushinteger(L, v); lua_setfield(L, -2, k); }
void set(lua_State* L, const char* k, bool v) { lua_pushboolean(L, v); lua_setfield(L, -2, k); }
void set(lua_State* L, const char* k, const std::string& v) { lua_pushlstring(L, v.data(), v.size()); lua_setfield(L, -2, k); }

const char* name(Process p) {
    switch (p) {
    case Process::Rough: return "rough";
    case Process::Contour: return "contour";
    case Process::Groove: return "groove";
    case Process::Thread: return "thread";
    case Process::Drill: return "drill";
    case Process::CutOff: return "cutoff";
    case Process::Code: return "code";
    case Process::Transfer: return "transfer";
    case Process::Holes: return "holes";
    case Process::MillContour: return "mill_contour";
    case Process::MillRough: return "mill_rough";
    case Process::MillThread: return "mill_thread";
    case Process::MillDynamic: return "mill_dynamic";
    case Process::Mill3D: return "mill_3d";
    }
    return "";
}
const char* name(HoleWork w) {
    switch (w) {
    case HoleWork::Drill: return "drill";
    case HoleWork::ChipBreak: return "chip";
    case HoleWork::Peck: return "peck";
    case HoleWork::Tap: return "tap";
    case HoleWork::Ream: return "ream";
    case HoleWork::Spiral: return "spiral";
    }
    return "";
}
const char* name(JawKind k) {
    switch (k) {
    case JawKind::Soft: return "soft jaws";
    case JawKind::Hard: return "hard jaws";
    case JawKind::SoftHigh: return "high soft jaws";
    case JawKind::Own: return "jaws";
    case JawKind::Segment: return "segment jaws";
    case JawKind::Drawn: return "drawn jaws";
    }
    return "";
}
const char* name(MoveKind k) {
    switch (k) {
    case MoveKind::Rapid: return "rapid";
    case MoveKind::Feed: return "feed";
    case MoveKind::Arc: return "arc";
    case MoveKind::Thread: return "thread";
    }
    return "";
}

std::vector<std::string> coolantCodes(const Machine& m, const Operation& op) {
    std::vector<std::string> out;
    for (const CoolantType& t : m.coolants) for (const CoolantUse& u : op.coolants) {
        if (u.id != t.id) continue;
        std::string code = t.code;
        for (const CoolantLevel& l : t.levels) if (l.name == u.level) code += l.code;
        if (!code.empty()) out.push_back(code);
    }
    return out;
}
// Coolant that was chosen but is not in the machine definition must not disappear in silence.
std::string missingCoolant(const Machine& m, const Operation& op) {
    for (const CoolantUse& u : op.coolants) {
        const auto t = std::ranges::find(m.coolants, u.id, &CoolantType::id);
        if (t == m.coolants.end()) return u.id;
        if (!u.level.empty() && std::ranges::find(t->levels, u.level, &CoolantLevel::name) == t->levels.end()) return t->name + ", " + u.level;
    }
    return {};
}

// A milling operation: the heights, and for every angle of the C axis the moves and the holes.
// The frame of the post is the one of the machine with G68, where Z points at the tool.
void buildMilling(lua_State* L, const Operation& op, const Tool* tool, const Toolpath& path, const Smoothing& smoothing, double u, bool centre) {
    const Milling& m = op.mill;
    const bool sub = op.side == Side::Sub, around = m.plane == MillPlane::Around;
    const double side = sub && around ? -1.0 : 1.0; // the second spindle holds the part the other way round
    // With a turning C axis the second word of the plane is the C axis itself: millimetres in the front, and degrees on the side.
    // C of the second spindle counts the other way, so a shape in the front is mirrored there, with its arcs.
    const bool polar = path.polar, rolled = path.rolled > 0, mirrored = sub && polar;
    const double sideY = mirrored ? -1.0 : side;
    lua_newtable(L);
    set(L, "around", around);
    set(L, "tilted", m.plane == MillPlane::Tilted);
    set(L, "front", m.plane == MillPlane::Front);
    set(L, "tilt", toolTilt(m));
    set(L, "polar", polar);
    set(L, "rolled", rolled);
    set(L, "turning", polar || rolled);
    set(L, "radius", path.rolled * u);
    set(L, "rapid_feed", 1000 * kTurningRapid * u);
    set(L, "work", std::string(name(m.work)));
    set(L, "safe", path.safe * u);
    set(L, "retract", path.retract * u);
    set(L, "bottom", path.bottom * u);
    set(L, "over", path.retract < path.safe - 1e-6);
    set(L, "feed", m.feed * u);
    set(L, "plunge", m.plungeFeed * u);
    set(L, "comp_centre", path.tableRadius > 0 && centre);
    set(L, "comp_edge", path.tableRadius > 0 && !centre);
    set(L, "comp_radius", path.tableRadius * u);
    set(L, "dwell", m.dwell);
    if (m.smooth && smoothing.on) {
        set(L, "smooth_on", smoothing.with(m.smoothLevel));
        if (!smoothing.off.empty()) set(L, "smooth_off", smoothing.off);
    }
    set(L, "check", m.toolCheck);
    set(L, "check_tolerance", m.checkTolerance * u);
    set(L, "pitch", (op.process == Process::MillThread ? op.pitch : tool ? tool->pitchMax : 0) * u);
    lua_newtable(L);
    int n = 0;
    for (const MillStation& s : path.stations) {
        lua_newtable(L);
        const double turned = rolled ? degrees(s.moves.front().to.y / path.rolled) : 0.0; // C where the path starts
        const double c = std::remainder((sub ? -1 : 1) * (s.angle + turned), 360.0);
        double start = std::abs(c) < 1e-6 ? 0.0 : c < 0 ? c + 360.0 : c, low = 0;
        if (rolled) for (const MillMove& k : s.moves) low = std::min(low, start + sideY * degrees((k.edge && !centre ? *k.edge : k.to).y / path.rolled) - (sub ? -1 : 1) * turned);
        start += 360.0 * std::ceil(-low / 360.0 - 1e-9); // never below zero on the way
        const auto across = [&](double y) { return rolled ? start + sideY * degrees(y / path.rolled) - (sub ? -1 : 1) * turned : sideY * y * u; };
        set(L, "c", start);
        lua_createtable(L, static_cast<int>(s.holes.size()), 0);
        int k = 0;
        for (const Hole& h : s.holes) {
            lua_createtable(L, 0, 2);
            set(L, "x", side * h.x * u);
            set(L, "y", side * h.y * u);
            lua_rawseti(L, -2, ++k);
        }
        lua_setfield(L, -2, "holes");
        lua_createtable(L, static_cast<int>(s.moves.size()), 0);
        k = 0;
        Point3 at{};
        for (const MillMove& move : s.moves) {
            lua_createtable(L, 0, 12);
            // With G41 and G42 the program follows the edge of the cutter, unless the document says the centre.
            const bool edge = move.edge && !centre;
            const Point3 to = edge ? *move.edge : move.to;
            const std::optional<Point3>& middle = edge ? move.edgeCentre : move.centre;
            set(L, "kind", std::string(name(middle ? move.kind : move.kind == MoveKind::Arc ? MoveKind::Feed : move.kind)));
            set(L, "x", side * to.x * u);
            set(L, "y", across(to.y));
            if (move.compensation) set(L, "comp", std::string(move.compensation == 3 ? "off" : (move.compensation == 1) != mirrored ? "left" : "right"));
            set(L, "z", move.to.z * u);
            if (move.feed > 0) set(L, "f", move.feed * u);
            if (move.rpm > 0) { set(L, "rpm", static_cast<int>(std::lround(move.rpm))); set(L, "dwell_ms", static_cast<int>(std::lround(move.dwell * 1000))); }
            if (middle) {
                set(L, "r", std::hypot(to.x - middle->x, to.y - middle->y) * u);
                set(L, "ccw", move.ccw != mirrored);
                set(L, "i", side * (middle->x - at.x) * u);
                set(L, "j", sideY * (middle->y - at.y) * u);
            }
            lua_rawseti(L, -2, ++k);
            at = to;
        }
        lua_setfield(L, -2, "moves");
        lua_rawseti(L, -2, ++n);
    }
    lua_setfield(L, -2, "stations");
    lua_setfield(L, -2, "mill");
}

struct Input {
    const Job* job;
    const std::vector<OperationResult>* results;
    std::vector<char> home; // for each operation: something is in the way from the one before with the same tool
};
// Protected: every Lua API call that can raise an error happens in here.
int buildJob(lua_State* L) {
    const auto& [job, results, home] = *static_cast<const Input*>(lua_touserdata(L, 1));
    // Lengths, feeds and speeds are given in the unit of the program.
    const double u = job->inch ? 1 / 25.4 : 1.0;
    lua_newtable(L);
    set(L, "inch", job->inch);
    set(L, "scale", u);
    set(L, "name", job->name);
    set(L, "part_comment", job->comment);
    set(L, "number", job->programNumber);
    set(L, "file", job->file);
    set(L, "revision", job->revision);
    set(L, "date", job->date);
    set(L, "version", job->version);
    set(L, "excerpt", job->excerpt);
    set(L, "length", job->partLength * u);
    set(L, "machine", job->machine.name);
    set(L, "spindles", job->machine.spindles);
    set(L, "spindle_distance", job->machine.spindleDistance * u);
    lua_newtable(L);
    set(L, "before", job->machine.toolCheck.before);
    set(L, "code", job->machine.toolCheck.code);
    set(L, "after", job->machine.toolCheck.after);
    lua_setfield(L, -2, "check");
    lua_newtable(L); // the prelude fills in the normal home position of the post
    set(L, "x_on", job->home.xOn);
    set(L, "z_on", job->home.zOn);
    set(L, "x", job->home.x * u);
    set(L, "z", job->home.z * u);
    lua_setfield(L, -2, "home");
    lua_newtable(L);
    for (int i = 0; i < 2; ++i) {
        const Chucking& c = job->chucking[static_cast<std::size_t>(i)];
        const ChuckType* type = job->machine.chuck(c.chuck);
        lua_newtable(L);
        const bool on = c.on && type && i < job->machine.spindles;
        set(L, "on", on);
        set(L, "name", on ? type->name : std::string());
        set(L, "jaws", std::string(on ? name(c.jaws) : ""));
        set(L, "jaw_height", c.jawHeight * u);
        set(L, "grip", c.grip * u);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "chucks");
    lua_newtable(L);
    int index = 0;
    std::vector<std::string> running;
    for (std::size_t i = 0; i < job->operations.size() && i < results->size(); ++i) {
        const Operation& op = job->operations[i];
        const OperationResult& r = (*results)[i];
        const bool sub = op.side == Side::Sub;
        const double zs = sub ? -1.0 : 1.0;
        const bool css = op.css && op.process != Process::Thread && op.process != Process::Drill && !mills(op.process); // these always have a fixed speed
        lua_newtable(L);
        set(L, "index", index + 1);
        set(L, "operation", op.tile > 0 ? op.tile : index + 1);
        set(L, "process", std::string(name(op.process)));
        set(L, "approach", std::string(op.approach == Approach::Outside ? "outside" : op.approach == Approach::Inside ? "inside" : "face"));
        set(L, "sub", sub);
        set(L, "comment", job->comments ? op.comment : std::string());
        set(L, "text_before", op.textBefore);
        set(L, "text_after", op.textAfter);
        set(L, "stop", op.stop);
        set(L, "measured", op.part == 1);
        if (op.part == 1 && r.path.lastCut > 0) { // a stop to measure
            lua_newtable(L);
            for (std::size_t k = 0; k < r.path.measure.size(); ++k) { lua_pushnumber(L, 2 * r.path.measure[k] * u); lua_rawseti(L, -2, static_cast<lua_Integer>(k + 1)); }
            lua_setfield(L, -2, "measure");
            set(L, "last_cut", (op.approach == Approach::Face ? 1 : 2) * r.path.lastCut * u);
        }
        set(L, "from_home", home[i] != 0);
        set(L, "code", op.code);
        set(L, "css", css);
        // The first coolant can share the line of the approach; the others get lines of their own.
        const auto codes = coolantCodes(job->machine, op);
        std::string more, change;
        for (std::size_t k = 1; k < codes.size(); ++k) more += (more.empty() ? "" : "\n") + codes[k];
        if (usesTool(op.process)) {
            if (codes != running) {
                if (!running.empty()) change = job->machine.coolantOff;
                for (const std::string& c : codes) change += (change.empty() ? "" : "\n") + c;
            }
            running = codes;
        }
        set(L, "coolant", codes.empty() ? std::string() : codes.front());
        set(L, "coolant_more", more);
        set(L, "coolant_change", change); // for an operation that goes on with the same tool
        set(L, "coolant_off", job->machine.coolantOff);
        set(L, "speed", static_cast<int>(std::lround(op.cuttingSpeed * (job->inch ? 3.280839895 : 1.0))));
        set(L, "max_rpm", static_cast<int>(std::lround(css ? op.maxRpm : op.rpm)));
        set(L, "feed", op.feed * u);
        set(L, "peck", op.peck * u);
        if (const Tool* t = findTool(*job, op); t && usesTool(op.process)) {
            set(L, "tool", t->number);
            set(L, "suffix", t->suffix);
            // Programs that simulate the code read the point angle here, and else they guess it.
            const bool angle = op.process == Process::Holes && t->kind == ToolKind::Drill && t->centre.empty() && t->name.find("DEG") == std::string::npos;
            set(L, "tool_name", angle ? t->name + (t->name.empty() ? "" : " ") + std::format("{:g}", t->pointAngle) + " DEG." : t->name);
            set(L, "nose_radius", t->noseRadius * u);
            set(L, "b", sub ? 180.0 - t->bAxis : t->bAxis);
            set(L, "ccw", t->rotation == Rotation::Ccw);
            double rpm = op.rpm;
            if (css && r.path.moves.size() > 0) {
                const double x = r.path.moves.size() > 1 && r.path.moves[1].kind == MoveKind::Rapid ? r.path.moves[1].to.x : r.path.moves[0].to.x;
                rpm = std::abs(x) < 1e-6 ? op.maxRpm : std::min(op.maxRpm, op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi * std::abs(x)));
            }
            set(L, "rpm", static_cast<int>(rpm + 1e-9));
            if (mills(op.process)) {
                set(L, "b", sub ? 180.0 - toolTilt(op.mill) : toolTilt(op.mill));
                set(L, "rpm", static_cast<int>(std::lround(op.rpm)));
                buildMilling(L, op, t, r.path, job->machine.smoothing, u, job->cutterCentre);
            }
        }
        set(L, "sync", r.together && usesTool(op.process)); // the spindles turn together, with both chucks on the part
        if (op.process == Process::Transfer) {
            lua_newtable(L);
            set(L, "w", op.transferW.value_or(0) * u);
            set(L, "press", op.pressDistance * u);
            set(L, "feed", op.pressFeed * u);
            set(L, "thrust", static_cast<int>(std::lround(op.thrust)));
            set(L, "hold", op.keepHold);
            set(L, "orient", op.orient);
            set(L, "c1", op.mainAngle);
            set(L, "c2", op.secondAngle);
            lua_setfield(L, -2, "transfer");
        }
        if (op.process == Process::Thread) {
            const Tool* t = findTool(*job, op);
            const double s = t && t->inside() ? -1.0 : 1.0;
            lua_newtable(L);
            set(L, "cycle", op.threadCycle);
            const int starts = std::max(1, op.threadStarts);
            set(L, "pitch", op.pitch * starts * u); // F is the lead
            set(L, "starts", starts);
            set(L, "distance", op.pitch * zs * u);  // between the starts
            // The words come from the path, which knows about shoulders and tapers.
            Point begin{}, end{*op.limits.zEnd, 0}, previous{};
            double out = 0;
            for (std::size_t n = 0; n < r.path.moves.size(); ++n) {
                const Move& m = r.path.moves[n];
                if (m.kind == MoveKind::Thread && n > 0) {
                    if (r.path.moves[n - 1].kind != MoveKind::Thread) { begin = previous; end = m.to; out = 0; }
                    else { out = std::abs(m.to.z - end.z); }
                }
                previous = m.to;
            }
            begin.z -= (starts - 1) * op.pitch;
            set(L, "start", zs * begin.z * u);
            const ThreadShape& form = threadShape(op.threadForm);
            const double crest = s * form.taper * out; // the cycle counts to the end of the run-out
            set(L, "angle", op.flankInfeed ? form.cycleAngle : 0);
            set(L, "run_out", static_cast<int>(std::clamp(std::lround(10.0 * out / (op.pitch * starts)), 0L, 99L)));
            set(L, "taper", -s * form.taper * (begin.z - end.z + out) * u);
            set(L, "depth", op.threadDepth * u);
            set(L, "first", op.firstCut * u);
            set(L, "allowance", 2.0 * op.threadAllowance * u); // diameter value
            set(L, "passes", std::max(1, op.springPasses));
            set(L, "x", 2.0 * (end.x + crest) * u);
            set(L, "z", zs * (end.z - out) * u);
            lua_setfield(L, -2, "thread");
        }
        lua_createtable(L, static_cast<int>(r.path.moves.size()), 0);
        Point at{};
        int k = 0;
        for (const Move& m : r.path.moves) {
            lua_createtable(L, 0, 6);
            set(L, "kind", std::string(name(m.kind)));
            set(L, "x", m.to.x * 2.0 * u);
            set(L, "z", m.to.z * zs * u);
            if (m.feed > 0) set(L, "f", m.feed * u);
            if (m.rpm > 0) set(L, "rpm", static_cast<int>(std::lround(m.rpm)));
            if (m.newInsert) set(L, "new_insert", true);
            if (m.center) {
                set(L, "r", distance(m.to, *m.center) * u);
                set(L, "ccw", m.ccw != sub);
                set(L, "i", (m.center->x - at.x) * u);
                set(L, "k", (m.center->z - at.z) * zs * u);
            }
            lua_rawseti(L, -2, ++k);
            at = m.to;
        }
        lua_setfield(L, -2, "moves");
        lua_rawseti(L, -2, ++index);
    }
    lua_setfield(L, -2, "operations");
    return 1;
}

int openLibraries(lua_State* L) { // no io, os, package or debug
    luaL_requiref(L, "_G", luaopen_base, 1);
    luaL_requiref(L, "table", luaopen_table, 1);
    luaL_requiref(L, "string", luaopen_string, 1);
    luaL_requiref(L, "math", luaopen_math, 1);
    lua_settop(L, 0);
    for (const char* unsafe : {"dofile", "loadfile", "load", "print", "collectgarbage"}) {
        lua_pushnil(L);
        lua_setglobal(L, unsafe);
    }
    return 0;
}

std::string message(lua_State* L) {
    std::size_t n = 0;
    const char* s = lua_tolstring(L, -1, &n);
    return s ? std::string(s, n) : std::string("unknown error in the post processor");
}

} // namespace

namespace {
// Lua formats numbers with the C locale of the process. With a Norwegian desktop
// that gives F0,25 instead of F0.25, so the post always runs with a decimal point.
class PointLocale {
public:
    PointLocale(const PointLocale&) = delete;
    PointLocale& operator=(const PointLocale&) = delete;
#ifdef _WIN32
    PointLocale() : mode_(_configthreadlocale(_ENABLE_PER_THREAD_LOCALE)), old_(std::setlocale(LC_NUMERIC, nullptr)) { std::setlocale(LC_NUMERIC, "C"); }
    ~PointLocale() { std::setlocale(LC_NUMERIC, old_.c_str()); _configthreadlocale(mode_); }
private:
    int mode_;
    std::string old_;
#else
    PointLocale() : own_(newlocale(LC_ALL_MASK, "C", nullptr)), old_(uselocale(own_)) {}
    ~PointLocale() { uselocale(old_); freelocale(own_); }
private:
    locale_t own_, old_;
#endif
};
} // namespace

std::expected<PostResult, std::string> runPost(const std::string& source, const std::string& chunk, const Job& job,
                                               const std::vector<OperationResult>& results) {
    const PointLocale decimalPoint;
    for (std::size_t i = 0; i < results.size(); ++i)
        if (!results[i].error.empty()) return std::unexpected("Operation " + std::to_string(i + 1) + ": " + results[i].error);
    if (std::ranges::any_of(job.operations, &Operation::off)) { // the program is made as if they were not there
        Job rest = job;
        std::vector<OperationResult> kept;
        rest.operations.clear();
        for (std::size_t i = 0; i < job.operations.size() && i < results.size(); ++i)
            if (!job.operations[i].off) { rest.operations.push_back(job.operations[i]); kept.push_back(results[i]); }
        auto made = runPost(source, chunk, rest, kept);
        if (made) for (std::size_t i = 0; i < job.operations.size() && i < results.size(); ++i) if (job.operations[i].off) made->parts.insert(made->parts.begin() + static_cast<std::ptrdiff_t>(i) + 1, std::string());
        return made;
    }
    if (job.machine.spindles < 2 && std::ranges::any_of(job.operations, [](const Operation& o) { return o.side == Side::Sub || o.process == Process::Transfer; }))
        return std::unexpected("The machine has only one spindle (MDD).");
    for (const Operation& op : job.operations) if (usesTool(op.process)) // the others have no coolant to choose
        if (const std::string c = missingCoolant(job.machine, op); !c.empty()) return std::unexpected("The coolant is not in the machine definition (MDD): " + c);
    if (const ToolCheck& c = job.machine.toolCheck; std::ranges::any_of(job.operations, [](const Operation& o) { return mills(o.process) && o.mill.toolCheck; })) {
        if (!c.on) return std::unexpected("The machine has no tool check (MDD).");
        if (c.code.empty()) return std::unexpected("The code for the tool check is missing (MDD).");
    }
    if (const Smoothing& s = job.machine.smoothing; std::ranges::any_of(job.operations, [](const Operation& o) { return mills(o.process) && o.mill.smooth; })) {
        if (!s.on) return std::unexpected("The machine has no smoothing of the path (MDD).");
        if (s.code.empty()) return std::unexpected("The code that smooths the path is missing (MDD).");
    }
    Limits_ limits;
#if LUA_VERSION_NUM >= 505
    State state(lua_newstate(allocate, &limits, 0));
#else
    State state(lua_newstate(allocate, &limits));
#endif
    lua_State* L = state.get();
    if (!L) return std::unexpected("Could not start the post processor.");
    lua_sethook(L, hook, LUA_MASKCOUNT, kHookInterval);
    const std::string name = "@" + chunk;
    lua_pushcfunction(L, openLibraries);
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) return std::unexpected(message(L));
    if (luaL_loadbufferx(L, kPrelude, std::char_traits<char>::length(kPrelude), "@prelude", "t") != LUA_OK || lua_pcall(L, 0, 1, 0) != LUA_OK)
        return std::unexpected(message(L));
    // Stack: run function from the prelude.
    if (luaL_loadbufferx(L, source.data(), source.size(), name.c_str(), "t") != LUA_OK || lua_pcall(L, 0, 1, 0) != LUA_OK)
        return std::unexpected(message(L));
    if (!lua_istable(L, -1)) return std::unexpected("The post processor file must return a table.");
    Input input{&job, &results, std::vector<char>(job.operations.size(), 0)};
    for (std::size_t i = 1; i < job.operations.size() && i < results.size(); ++i) {
        const Operation &a = job.operations[i - 1], &b = job.operations[i];
        const Tool *s = findTool(job, a), *t = findTool(job, b);
        if (!s || !t || !usesTool(a.process) || !usesTool(b.process) || mills(a.process) || mills(b.process) || a.side != b.side || s->number != t->number || s->suffix != t->suffix) continue;
        input.home[i] = !sameToolGoesOn(*t, results[i - 1], results[i], b.side == Side::Sub ? 1 : 0, b.process == Process::Thread);
    }
    lua_pushcfunction(L, buildJob);
    lua_pushlightuserdata(L, &input);
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) return std::unexpected(message(L));
    if (lua_pcall(L, 2, 4, 0) != LUA_OK) return std::unexpected(message(L));
    PostResult out;
    out.frame = message(L);
    lua_pop(L, 1);
    for (lua_Integer i = 1, n = static_cast<lua_Integer>(lua_rawlen(L, -1)); i <= n; ++i) {
        lua_rawgeti(L, -1, i);
        out.parts.push_back(message(L));
        lua_pop(L, 1);
    }
    lua_pop(L, 1);
    out.extension = message(L);
    lua_pop(L, 1);
    out.text = message(L);
    return out;
}

} // namespace nc
