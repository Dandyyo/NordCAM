#include "core/post.hpp"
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

// Protected: every Lua API call that can raise an error happens in here.
int buildJob(lua_State* L) {
    const auto& [job, results] = *static_cast<const std::pair<const Job*, const std::vector<OperationResult>*>*>(lua_touserdata(L, 1));
    lua_newtable(L);
    set(L, "name", job->name);
    set(L, "part_comment", job->comment);
    set(L, "number", job->programNumber);
    set(L, "length", job->partLength);
    lua_newtable(L);
    int index = 0;
    std::vector<std::string> running;
    for (std::size_t i = 0; i < job->operations.size() && i < results->size(); ++i) {
        const Operation& op = job->operations[i];
        const OperationResult& r = (*results)[i];
        const bool sub = op.side == Side::Sub;
        const double zs = sub ? -1.0 : 1.0;
        lua_newtable(L);
        set(L, "index", index + 1);
        set(L, "process", std::string(name(op.process)));
        set(L, "approach", std::string(op.approach == Approach::Outside ? "outside" : op.approach == Approach::Inside ? "inside" : "face"));
        set(L, "sub", sub);
        set(L, "comment", job->comments ? op.comment : std::string());
        set(L, "text_before", op.textBefore);
        set(L, "text_after", op.textAfter);
        set(L, "stop", op.stop);
        set(L, "code", op.code);
        set(L, "css", op.css);
        // The first coolant can share the line of the approach; the others get lines of their own.
        const auto codes = coolantCodes(job->machine, op);
        std::string more, change;
        for (std::size_t k = 1; k < codes.size(); ++k) more += (more.empty() ? "" : "\n") + codes[k];
        if (op.process != Process::Code) {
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
        set(L, "speed", static_cast<int>(std::lround(op.cuttingSpeed)));
        set(L, "max_rpm", static_cast<int>(std::lround(op.css ? op.maxRpm : op.rpm)));
        set(L, "feed", op.feed);
        set(L, "peck", op.peck);
        if (const Tool* t = findTool(*job, op); t && op.process != Process::Code) {
            set(L, "tool", t->number);
            set(L, "suffix", t->suffix);
            set(L, "tool_name", t->name);
            set(L, "nose_radius", t->noseRadius);
            set(L, "b", sub ? 180.0 - t->bAxis : t->bAxis);
            set(L, "ccw", t->rotation == Rotation::Ccw);
            double rpm = op.rpm;
            if (op.css && r.path.moves.size() > 0) {
                const double x = r.path.moves.size() > 1 && r.path.moves[1].kind == MoveKind::Rapid ? r.path.moves[1].to.x : r.path.moves[0].to.x;
                rpm = std::abs(x) < 1e-6 ? op.maxRpm : std::min(op.maxRpm, op.cuttingSpeed * 1000.0 / (2.0 * std::numbers::pi * std::abs(x)));
            }
            set(L, "rpm", static_cast<int>(rpm + 1e-9));
        }
        if (op.process == Process::Thread) {
            const Tool* t = findTool(*job, op);
            const double s = t && t->inside() ? -1.0 : 1.0;
            lua_newtable(L);
            set(L, "cycle", op.threadCycle);
            const int starts = std::max(1, op.threadStarts);
            set(L, "pitch", op.pitch * starts); // F is the lead
            set(L, "starts", starts);
            set(L, "distance", op.pitch * zs);  // between the starts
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
            set(L, "start", zs * begin.z);
            const ThreadShape& form = threadShape(op.threadForm);
            const double crest = s * form.taper * out; // the cycle counts to the end of the run-out
            set(L, "angle", op.flankInfeed ? form.cycleAngle : 0);
            set(L, "run_out", static_cast<int>(std::clamp(std::lround(10.0 * out / (op.pitch * starts)), 0L, 99L)));
            set(L, "taper", -s * form.taper * (begin.z - end.z + out));
            set(L, "depth", op.threadDepth);
            set(L, "first", op.firstCut);
            set(L, "allowance", 2.0 * op.threadAllowance); // diameter value
            set(L, "passes", std::max(1, op.springPasses));
            set(L, "x", 2.0 * (end.x + crest));
            set(L, "z", zs * (end.z - out));
            lua_setfield(L, -2, "thread");
        }
        lua_createtable(L, static_cast<int>(r.path.moves.size()), 0);
        Point at{};
        int k = 0;
        for (const Move& m : r.path.moves) {
            lua_createtable(L, 0, 6);
            set(L, "kind", std::string(name(m.kind)));
            set(L, "x", m.to.x * 2.0);
            set(L, "z", m.to.z * zs);
            if (m.feed > 0) set(L, "f", m.feed);
            if (m.center) {
                set(L, "r", distance(m.to, *m.center));
                set(L, "ccw", m.ccw != sub);
                set(L, "i", m.center->x - at.x);
                set(L, "k", (m.center->z - at.z) * zs);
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
    for (const Operation& op : job.operations)
        if (const std::string c = missingCoolant(job.machine, op); !c.empty()) return std::unexpected("The coolant is not in the machine definition (MDD): " + c);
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
    std::pair<const Job*, const std::vector<OperationResult>*> input{&job, &results};
    lua_pushcfunction(L, buildJob);
    lua_pushlightuserdata(L, &input);
    if (lua_pcall(L, 1, 1, 0) != LUA_OK) return std::unexpected(message(L));
    if (lua_pcall(L, 2, 2, 0) != LUA_OK) return std::unexpected(message(L));
    PostResult out;
    out.extension = message(L);
    lua_pop(L, 1);
    out.text = message(L);
    return out;
}

} // namespace nc
