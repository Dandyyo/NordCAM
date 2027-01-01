#include "report.hpp"
#include "core/catalog.hpp"
#include "dialogs.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QBuffer>
#include <QCheckBox>
#include <QDate>
#include <QFile>
#include <QFormLayout>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QTextBrowser>
#include <QTextDocument>
#include <algorithm>
#include <numbers>
#include <cmath>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Report) };
QString esc(const QString& t) { return t.trimmed().toHtmlEscaped().replace('\n', "<br>"); }
QString esc(const std::string& t) { return esc(QString::fromStdString(t)); }
QString heading(const QString& t) { return "<h2>" + t + "</h2>\n"; }
using Row = std::pair<QString, QString>; // the second one is HTML
// Names and values in two columns beside each other; what is empty is left out.
QString facts(std::vector<Row> rows) {
    std::erase_if(rows, [](const Row& r) { return r.second.isEmpty(); });
    if (rows.empty()) return {};
    QString out = "<table class=\"facts\" width=\"100%\" cellspacing=\"0\" cellpadding=\"3\">\n";
    const std::size_t half = (rows.size() + 1) / 2;
    const auto cell = [&](std::size_t i) {
        return i < rows.size() ? "<td width=\"18%\" class=\"name\">" + rows[i].first.toHtmlEscaped() + "</td><td width=\"32%\">" + rows[i].second + "</td>" : QStringLiteral("<td></td><td></td>");
    };
    for (std::size_t i = 0; i < half; ++i) out += "<tr>" + cell(i) + cell(i + half) + "</tr>\n";
    return out + "</table>\n";
}
QString list(const QStringList& titles, const std::vector<QStringList>& rows) {
    QString out = "<table class=\"list\" width=\"100%\" border=\"1\" cellspacing=\"0\" cellpadding=\"4\">\n<thead><tr>";
    for (const QString& t : titles) out += "<th align=\"left\">" + t + "</th>";
    out += "</tr></thead>\n<tbody>\n";
    for (const QStringList& r : rows) {
        out += "<tr>";
        for (const QString& c : r) out += "<td>" + c + "</td>";
        out += "</tr>\n";
    }
    return out + "</tbody></table>\n";
}
QString feedText(double mm) { return inches() ? num(mm / 25.4, 5) + " in" : num(mm) + " mm"; }
QString turns() { return Text::tr("rpm"); }

// A small picture in the page itself.
QString picture(const QImage& image, const QString& size) {
    QByteArray bytes;
    QBuffer to(&bytes);
    to.open(QIODevice::WriteOnly);
    image.save(&to, "PNG");
    return "<img " + size + " src=\"data:image/png;base64," + QString::fromLatin1(bytes.toBase64()) + "\">";
}
QString measuredAt(const Tool& t) {
    if (t.groove()) return Text::tr("Measured corner: %1").arg(t.facing() ? t.otherCorner ? Text::tr("farthest from the centre") : Text::tr("nearest the centre") : t.otherCorner ? Text::tr("farthest from the chuck") : Text::tr("nearest the chuck"));
    if (t.crossing && (t.kind == ToolKind::Outside || t.kind == ToolKind::Inside)) return Text::tr("Measured to where the measuring lines cross");
    return {};
}
// The angle of the head and the way the spindle turns, which a milling tool gets from the process.
QStringList heldAt(const Tool& t, bool turns) {
    if (t.milling()) return t.rotation == Rotation::Ccw ? QStringList{Text::tr("left-hand (M4)")} : QStringList{};
    return turns ? QStringList{"B" + num(t.bAxis) + "°", t.rotation == Rotation::Ccw ? "M204" : "M203"} : QStringList{};
}
QString startOf(const Operation& o) { // of a drill, when it is down in a hole
    return o.drillStart == DrillStart::Hole ? Text::tr("starts where the hole ends") : o.drillStart == DrillStart::Depth && o.startDepth > 0 ? Text::tr("starts at depth %1").arg(lenUnit(o.startDepth)) : QString();
}
QString detailsOf(const Operation& o) {
    QStringList out;
    switch (o.process) {
    case Process::Rough: out << Text::tr("depth of cut %1").arg(lenUnit(o.depthOfCut)); break;
    case Process::Contour: if (const int n = o.part == 1 ? std::max(1, o.cuts - 1) : (o.part == 2 ? 1 : o.cuts) + o.springCuts; n > 1) out << Text::tr("%n cuts", nullptr, n); break;
    case Process::Thread:
        out << "⌀" + lenUnit(o.threadDiameter) + " × " + lenUnit(o.pitch) + (o.threadStarts > 1 ? ", " + Text::tr("%n starts", nullptr, o.threadStarts) : QString());
        break;
    case Process::Drill: out << Text::tr("depth %1").arg(lenUnit(o.depth)); if (const QString s = startOf(o); !s.isEmpty()) out << s; break;
    case Process::Transfer: if (o.transferW) out << "W " + lenUnit(*o.transferW); if (o.keepHold) out << Text::tr("both chucks stay closed"); break;
    case Process::Holes:
        out << Text::tr("%n holes", nullptr, static_cast<int>(o.mill.holes.size()) * o.mill.count) << Text::tr("depth %1").arg(lenUnit(o.depth));
        if (const QString s = startsInHole(o.mill.work) ? startOf(o) : QString(); !s.isEmpty()) out << s;
        if (o.mill.count > 1) out << Text::tr("%1 places from C%2°").arg(o.mill.count).arg(num(o.mill.angle));
        break;
    case Process::MillContour:
        out << Text::tr("depth %1").arg(lenUnit(o.mill.chamfer > 0 && o.depth <= 0 ? o.mill.chamfer : o.depth));
        if (o.mill.compensation && !o.onLine) out << QStringLiteral("G41/G42");
        if (o.mill.count > 1) out << Text::tr("%1 places from C%2°").arg(o.mill.count).arg(num(o.mill.angle + o.mill.shapeAngle));
        break;
    case Process::MillThread:
        out << milledThreadName(o) << Text::tr("%n holes", nullptr, static_cast<int>(o.mill.holes.size()) * o.mill.count) << Text::tr("depth %1").arg(lenUnit(o.depth));
        if (o.mill.compensation) out << QStringLiteral("G41/G42");
        if (o.mill.count > 1) out << Text::tr("%1 places from C%2°").arg(o.mill.count).arg(num(o.mill.angle));
        break;
    case Process::MillRough:
    case Process::MillDynamic:
        if (!onModel(o)) out << Text::tr("depth %1").arg(lenUnit(o.depth));
        else {
            out << Text::tr("directly on the model") << Text::tr("depth of cut %1").arg(lenUnit(o.depthOfCut));
            if (o.mill.stepUp > 0) out << Text::tr("steps of %1").arg(lenUnit(o.mill.stepUp));
            if (!o.mill.faces.empty()) out << Text::tr("%n faces", nullptr, static_cast<int>(o.mill.faces.size()));
        }
        out << Text::tr("stepover %1").arg(lenUnit(o.mill.sideStep));
        if (o.mill.onlyLeft && !onModel(o)) out << Text::tr("only where more than %1 is left").arg(lenUnit(o.mill.leftOver));
        if (o.process == Process::MillRough && (o.entry.on || o.exit.on)) out << Text::tr("entry and exit along the wall");
        if (o.mill.before > 0) out << Text::tr("rest after ⌀%1").arg(lenUnit(o.mill.before));
        if (o.mill.count > 1) out << Text::tr("%1 places from C%2°").arg(o.mill.count).arg(num(o.mill.angle + o.mill.shapeAngle));
        break;
    case Process::Mill3D:
        if (o.mill.surface != SurfaceWork::Levels) out << Text::tr("stepover %1").arg(lenUnit(o.mill.sideStep));
        if (o.mill.surface != SurfaceWork::Pattern) out << Text::tr("levels every %1").arg(lenUnit(o.depthOfCut));
        if (!o.mill.faces.empty()) out << Text::tr("%n faces", nullptr, static_cast<int>(o.mill.faces.size()));
        if (o.mill.onlyLeft) out << Text::tr("only where more than %1 is left").arg(lenUnit(o.mill.leftOver));
        if (o.mill.count > 1) out << Text::tr("%1 places from C%2°").arg(o.mill.count).arg(num(o.mill.angle + o.mill.shapeAngle));
        break;
    default: break;
    }
    if (o.mill.above > 0 && (followsShape(o.process) || clearsArea(o.process))) out << Text::tr("starts %1 above the surface").arg(lenUnit(o.mill.above));
    if (o.mill.turning && (followsShape(o.process) || clearsArea(o.process))) out << Text::tr("C axis turning");
    if (mills(o.process) && o.mill.plane == MillPlane::Tilted) out << QStringLiteral("B%1°").arg(num(o.side == Side::Sub ? 180 - o.mill.tilt : o.mill.tilt));
    if (o.finishStock > 0 && (o.process == Process::Rough || clearsArea(o.process) || followsModel(o.process))) out << Text::tr("leaves %1").arg(lenUnit(o.finishStock));
    if (o.stop == 1) out << Text::tr("optional stop after it");
    if (o.stop == 2) out << Text::tr("program stop after it");
    return out.join(", ");
}
QString jaws(const Chucking& c, const ChuckType* type, const Held& held, const RpmLimit& limit, const Region& stock) {
    QString angles;
    if (c.each && c.jaws != JawKind::Segment) {
        QStringList a;
        for (const HeldJaw& j : held.jaws) a << num(j.angle, 1) + "°";
        angles = a.join(", ");
    }
    const bool segment = c.jaws == JawKind::Segment;
    const auto box = bounds(stock);
    return facts({
        {Text::tr("Chuck"), type ? esc(type->name) : QString()},
        {Text::tr("Jaws"), (c.shape() ? QString::fromStdString(c.drawn->name) : jawName(c.jaws)).toHtmlEscaped()},
        {Text::tr("Number of jaws"), QString::number(c.count)},
        {Text::tr("Placed at"), angles},
        {Text::tr("Holds the work at"), held.workRadius > 0 ? "⌀" + lenUnit(2 * held.workRadius) : QString()},
        {Text::tr("Work into the jaws"), lenUnit(c.grip)},
        {Text::tr("Front of the jaws"), "Z" + lenUnit(held.front)},
        {Text::tr("The stock sticks out of the jaws"), box && held.workRadius > 0 && box->zMax > held.front ? lenUnit(box->zMax - held.front) : QString()},
        {Text::tr("Largest spindle speed"), limit.by == RpmLimit::By::Nothing ? QString() : num(limit.rpm, 0) + " " + turns()},
        {segment ? Text::tr("Diameter of the segments") : Text::tr("Length and width"), segment ? lenUnit(c.segmentDiameter) : lenUnit(c.jawLength) + " × " + lenUnit(c.jawWidth)},
        {Text::tr("Height of the jaws"), lenUnit(c.jawHeight)},
        {Text::tr("Radius of the outer end"), !segment && c.endRadius > 0 ? lenUnit(c.endRadius) : QString()},
    });
}
constexpr auto kStyle = R"(<style>
body { font-family: Inter, "Segoe UI", sans-serif; font-size: 9pt; color: #101418; background: #ffffff; }
h1 { font-size: 18pt; margin-bottom: 2px; }
h2 { font-size: 11pt; margin-top: 14px; margin-bottom: 4px; }
table.list { border-collapse: collapse; border-color: #b0b8c0; border-style: solid; }
th { background-color: #e8ecf0; font-size: 8pt; }
td { font-size: 9pt; vertical-align: top; }
td.name { color: #5a6670; }
.dim { color: #5a6670; }
.bad { color: #c02020; }
img { max-width: 100%; }
</style>)";
} // namespace

QString toolId(const Tool& t) { return QStringLiteral("T%1.%2").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')); }
QString toolId(const Tool& t, const std::vector<Tool>& all) { return std::ranges::count(all, t.number, &Tool::number) > 1 ? toolId(t) : QStringLiteral("T%1").arg(t.number); }
QString toolMeasures(const Tool& t) {
    const auto l = [&](double mm) { return len(mm, t.inch) + (t.inch ? " in" : " mm"); };
    if (!t.centre.empty() && t.kind == ToolKind::Drill) return QString::fromStdString(t.centre) + " " + l(t.diameter) + " / " + l(t.bodyDiameter);
    if (t.milling()) return millMeasures(t);
    if (t.kind == ToolKind::Drill) return "⌀" + l(t.diameter) + ", " + num(t.pointAngle, 1) + "°";
    const QString nose = "R " + l(t.noseRadius);
    if (t.groove()) {
        QStringList out{Text::tr("width %1").arg(l(t.width)), nose};
        if (t.edgeLength > 0) out << Text::tr("up to %1 deep").arg(l(t.edgeLength));
        if (t.facing() && t.faceMax > 0) out << Text::tr("first cut ⌀%1 to ⌀%2").arg(len(t.faceMin, t.inch), l(t.faceMax));
        else if (t.facing() && t.faceMin > 0) out << Text::tr("first cut from ⌀%1").arg(l(t.faceMin));
        return out.join(", ");
    }
    if (t.threading()) {
        const ThreadShape& form = threadShape(t.threadForm);
        const QString tip = t.tipFlat > 0 ? Text::tr("flat tip %1").arg(l(t.tipFlat)) : nose;
        const auto pitch = [&](double p) { return form.inch ? num(25.4 / p, 2) : len(p, t.inch); };
        const QString unit = form.inch ? QStringLiteral(" TPI") : t.inch ? QStringLiteral(" in") : QStringLiteral(" mm");
        if (t.fullProfile && t.pitchMax > 0) return Text::tr("full profile %1 P %2").arg(QLatin1String(form.code), pitch(t.pitchMax) + unit) + ", " + tip;
        const QString range = t.pitchMin > 0 && t.pitchMax > 0 ? ", P " + pitch(t.pitchMin) + "–" + pitch(t.pitchMax) + unit : t.pitchMax > 0 ? ", " + Text::tr("P up to %1").arg(pitch(t.pitchMax) + unit) : QString();
        return num(form.lead + form.trail, 1) + "°" + range + ", " + tip;
    }
    return nose + ", κ " + num(t.leadAngle, 1) + "°";
}
QString toolAbout(const Tool& t, bool turns) {
    QStringList out{t.milling() ? millFormName(t.mill.form) : toolKindName(t.kind), toolMeasures(t)};
    out << heldAt(t, turns) << QString::fromStdString(t.holder).trimmed() << QString::fromStdString(t.comment).trimmed();
    out.removeAll(QString());
    return out.join(QStringLiteral("  ·  "));
}
QString speedOf(const Operation& o, const QString& between) {
    if (!usesTool(o.process)) return {};
    if (o.css && o.process != Process::Thread && o.process != Process::Drill && !mills(o.process)) return speedText(o.cuttingSpeed) + between + Text::tr("max %1").arg(num(o.maxRpm, 0) + " " + turns());
    return num(o.rpm, 0) + " " + turns();
}
QString feedOf(const Operation& o) {
    if (!usesTool(o.process) || o.process == Process::Thread) return {}; // a thread has its pitch
    return mills(o.process) ? feedText(o.mill.feed) + "/" + Text::tr("min") : feedText(o.feed) + "/" + Text::tr("rev");
}
double depthOfCutIn(const Operation& o) {
    switch (o.process) {
    case Process::Rough: return o.depthOfCut;
    case Process::Groove: return o.grooveRough == GrooveRough::Layers || o.grooveRough == GrooveRough::Turn || o.grooveRough == GrooveRough::Dynamic ? o.depthOfCut : 0;
    case Process::Holes: return o.mill.work == HoleWork::Spiral ? o.depthOfCut : 0;
    case Process::MillContour: return o.mill.chamfer > 0 || !o.mill.depths.empty() ? 0 : o.depth > 0 ? std::min(o.depthOfCut, o.depth) : o.depthOfCut;
    case Process::MillRough: case Process::MillDynamic: return o.mill.depths.empty() ? o.depthOfCut : 0;
    case Process::Mill3D: return o.mill.surface == SurfaceWork::Pattern ? 0 : o.depthOfCut;
    default: return 0;
    }
}
QString sideOf(const Operation& o) { return usesTool(o.process) && o.process != Process::Drill && o.process != Process::CutOff && !mills(o.process) ? approachName(o.approach) : QString(); }
QString operationAbout(const Operation& o, const Tool* t) {
    QStringList what{sideOf(o)}, data{speedOf(o, ", "), feedOf(o)}, out;
    if (t) what << toolId(*t) + " " + QString::fromStdString(t->name);
    for (QStringList* l : {&what, &data}) l->removeAll(QString());
    for (const QString& line : {what.join(QStringLiteral("  ·  ")), detailsOf(o), data.join(QStringLiteral("  ·  "))}) if (!line.isEmpty()) out << line;
    return out.join("\n");
}

// As a clock would say them.
QString clockText(double minutes) {
    const auto s = static_cast<long>(std::lround(minutes * 60));
    if (s >= 3600) return Text::tr("%1 h %2 min").arg(s / 3600).arg(s % 3600 / 60, 2, 10, QLatin1Char('0'));
    return Text::tr("%1 min %2 s").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString partsText(const ToolUse& use, double life) {
    if (life <= 0 || use.cutting <= 0) return {};
    const int n = use.parts(life);
    return n > 0 ? Text::tr("%n parts for each edge", nullptr, n) : Text::tr("%1 edges for each part").arg(static_cast<int>(std::ceil(use.cutting / life - 1e-9)));
}

QString reportHtml(const State& s, const ReportData& d) {
    const Setup& setup = s.setup;
    const JobInfo& i = setup.info;
    const bool ready = !d.results.empty() && d.results.size() == d.job.operations.size();
    bool whole = false;
    const int count = i.quantity.trimmed().toInt(&whole); // "20 and 2 for testing" is not a number
    QString out = "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>" + esc(setup.name) + "</title>" + kStyle + "</head><body>\n";
    out += "<h1>" + esc(setup.name) + "</h1>\n<p class=\"dim\">" + Text::tr("Job report") + " · " + Text::tr("program %1").arg(setup.programNumber) + " · " + esc(d.job.machine.name) + "</p>\n";
    out += facts({{Text::tr("Customer"), esc(i.customer)}, {Text::tr("Order"), esc(i.order)}, {Text::tr("Drawing"), esc(i.drawing)}, {Text::tr("Revision"), esc(i.revision)},
                  {Text::tr("Quantity"), esc(i.quantity)}, {Text::tr("Programmed by"), esc(i.programmer)}, {Text::tr("Date"), i.date.trimmed().isEmpty() ? QDate::currentDate().toString("dd.MM.yyyy") : esc(i.date)},
                  {Text::tr("File"), esc(d.file)}, {Text::tr("NC program"), esc(d.program) + (d.older ? "<br><span class=\"bad\">" + Text::tr("The part has been changed since the program was made.") + "</span>" : QString())},
                  {Text::tr("Total time"), ready ? clockText(d.minutes) + " <span class=\"dim\">(" + Text::tr("tool changes %1").arg(clockText(d.changing)) + ")</span>" : QString()},
                  {Text::tr("Time for %1 parts").arg(count), ready && whole && count > 1 ? clockText(d.minutes * count) : QString()}});
    if (!setup.comment.trimmed().isEmpty()) out += "<p>" + esc(setup.comment) + "</p>\n";

    out += heading(Text::tr("Stock"));
    const std::size_t which = static_cast<std::size_t>(std::clamp(setup.material, 0, static_cast<int>(materials().size()) - 1));
    // Where Z0 is, and what the post calls that zero point.
    const auto zero = [&](std::size_t k) {
        const QString code = d.zero[k].isEmpty() ? QString() : esc(d.zero[k]) + ", ";
        return code + (!d.job.machine.turns() ? setup.block.on && setup.block.zeroBelow ? Text::tr("Z0 = underside of the finished part") : Text::tr("Z0 = top of the finished part") : k ? Text::tr("Z0 = finished front face on that spindle") : Text::tr("Z0 = finished front face"));
    };
    const auto stock = [&](const Region& r, double length, const std::optional<Box3>& block, std::size_t k) {
        const auto box = bounds(r);
        if (!box) return QString();
        const double wide = block ? block->x1 - block->x0 : 0, high = block ? block->y1 - block->y0 : 0, hole = std::numbers::pi * box->xMin * box->xMin;
        const double kilos = (block ? (wide * high - hole) * (box->zMax - box->zMin) : revolvedVolume(r)) / 1000 * materials()[which].density / 1000;
        const bool other = k == 0 && d.job.second.stock.empty() && std::ranges::any_of(d.job.operations, [](const Operation& o) { return o.side == Side::Sub && !o.off; }); // the part goes over
        return facts({{Text::tr("Zero point"), zero(k)}, {Text::tr("Zero point, second spindle"), other ? zero(1) : QString()}, {Text::tr("Material"), esc(materials()[which].name)}, {Text::tr("Size"), (block ? len(wide) + " × " + lenUnit(high) : "⌀" + lenUnit(2 * box->xMax)) + (box->xMin > 0.001 ? " / ⌀" + lenUnit(2 * box->xMin) : QString()) + " × " + lenUnit(box->zMax - box->zMin)},
                      {Text::tr("Length of the finished part"), lenUnit(length)}, {d.job.machine.turns() ? Text::tr("In front of Z0") : Text::tr("Stock above the part"), lenUnit(box->zMax)}, {Text::tr("Weight, about"), num(kilos, kilos < 10 ? 2 : 1) + " kg"}});
    };
    out += stock(d.job.work.stock, d.job.partLength, d.job.blocks[0], 0);
    if (const QString second = stock(d.job.second.stock, d.job.secondLength, d.job.blocks[1], 1); !second.isEmpty()) out += heading(Text::tr("Stock on the second spindle")) + second;

    if (!d.picture.isNull()) {
        out += "<p align=\"center\">" + picture(d.picture, QStringLiteral("width=\"%1\"").arg(std::min(480, 300 * d.picture.width() / d.picture.height()))) + "</p>\n";
    }

    QString held;
    for (const int k : {0, 1}) {
        const Chucking& c = setup.chucking[static_cast<std::size_t>(k)];
        if (!c.on || k >= d.job.machine.spindles || !ready) continue;
        // The main spindle holds the work from the start; what the second one holds is known when it has got the part.
        const Held& h = (k == 0 ? d.results.front() : d.results.back()).held[static_cast<std::size_t>(k)];
        Region in = k == 0 ? d.job.work.stock : d.job.second.stock;
        for (std::size_t n = 0; k == 1 && in.empty() && n < d.results.size(); ++n) if (const Operation& o = d.job.operations[n]; o.process == Process::Transfer && o.side == Side::Main && !o.off) in = d.results[n].stocks[1];
        held += heading(k ? Text::tr("Chuck and jaws, second spindle") : Text::tr("Chuck and jaws, main spindle")) + jaws(c, d.job.machine.chuck(c.chuck), h, rpmLimit(d.job.machine, setup.chucking, k), in);
    }
    out += held;
    if (!i.clamping.trimmed().isEmpty()) out += (held.isEmpty() ? heading(Text::tr("Clamping")) : QString()) + "<p>" + esc(i.clamping) + "</p>\n";
    if (d.job.home.xOn || d.job.home.zOn)
        out += "<p>" + Text::tr("Home position of this part, in machine coordinates: %1").arg((d.job.home.xOn ? "X" + lenUnit(d.job.home.x) + " " : QString()) + (d.job.home.zOn ? "Z" + lenUnit(d.job.home.z) : QString())) + "</p>\n";

    // Only the tools that are used, in the order they come.
    std::vector<QStringList> rows;
    std::vector<const Tool*> seen;
    for (const Operation& first : d.job.operations) {
        const Tool* t = usesTool(first.process) && !first.off ? findTool(d.job, first) : nullptr;
        if (!t || std::ranges::find(seen, t) != seen.end()) continue;
        seen.push_back(t);
        QStringList used;
        double least = 0;
        bool known = ready; // of all the operations it is used in
        for (std::size_t k = 0; k < d.job.operations.size(); ++k) {
            const Operation& o = d.job.operations[k];
            if (!usesTool(o.process) || o.off || findTool(d.job, o) != t) continue;
            used << QString::number(o.tile);
            if (!known) continue;
            least = std::max(least, d.results[k].stickOut);
            known = d.results[k].stickOut > 0;
        }
        const ToolUse use = toolUse(d.job, d.results, *t);
        const QString parts = partsText(use, t->life);
        const QString code = QString::fromStdString(insertCode(*t)); // the name can be the user's own
        QStringList more{code.compare(QString::fromStdString(t->name).trimmed(), Qt::CaseInsensitive) ? esc(code) : QString(), esc(t->comment), t->material.empty() ? QString() : Text::tr("grade %1").arg(esc(t->material)), measuredAt(*t)};
        more.removeAll(QString());
        const auto l = [&](double mm) { return len(mm, t->inch) + (t->inch ? " in" : " mm"); };
        QStringList holder{esc(t->holder), heldAt(*t, d.job.machine.turns()).join(", "), t->holderLength > 0 ? (t->onAxis() ? Text::tr("the holder is %1 out of the mount") : Text::tr("%1 from the tip to the mount")).arg(l(t->holderLength)) : QString(), t->minHole > 0 && t->inside() ? Text::tr("smallest hole %1").arg(l(t->minHole)) : QString()};
        if (t->onAxis() && t->edgeLength > 0) holder << (known ? Text::tr("%1 out of the holder, at least %2").arg(l(t->edgeLength), least <= t->edgeLength && upwards(least, t->inch) > t->edgeLength ? l(t->edgeLength) : upTo(least, t->inch)) : Text::tr("%1 out of the holder").arg(l(t->edgeLength)));
        holder.removeAll(QString());
        rows.push_back({picture(toolIcon(*t).pixmap(QSize(72, 72), 1).toImage(), "width=\"26\" height=\"26\"") + "<br><b>" + toolId(*t) + "</b>", "<b>" + esc(t->name) + "</b><br>" + (t->milling() ? millFormName(t->mill.form) : toolKindName(t->kind)) + (more.isEmpty() ? QString() : "<br><span class=\"dim\">" + more.join("<br>") + "</span>"),
                        toolMeasures(*t), holder.join("<br>"), used.join(", "), ready ? clockText(use.cutting) + (parts.isEmpty() ? QString() : "<br>" + parts) : "…"});
    }
    if (!rows.empty()) out += heading(Text::tr("Tools")) + list({Text::tr("No."), Text::tr("Tool"), Text::tr("Measures"), Text::tr("Holder"), Text::tr("Operations"), Text::tr("In the cut")}, rows);

    rows.clear();
    for (std::size_t k = 0; k < d.job.operations.size(); ++k) {
        const Operation& o = d.job.operations[k];
        if (o.off) continue; // the report is for the program as it is posted
        const Tool* t = usesTool(o.process) ? findTool(d.job, o) : nullptr;
        QString name = "<b>" + operationName(o) + "</b>";
        if (const QString side = sideOf(o); t && !side.isEmpty()) name += ", " + side.toLower();
        if (d.job.machine.spindles > 1 && o.side == Side::Sub) name += "<br>" + Text::tr("second spindle");
        if (!o.comment.empty()) name += "<br>" + esc(o.comment);
        if (ready) {
            const OperationResult& r = d.results[k];
            if (!r.error.empty()) name += "<br><span class=\"bad\">" + esc(coreText(r.error)) + "</span>";
            for (const Problem& p : r.problems) name += "<br><span class=\"bad\">" + esc(coreText(p)) + "</span>";
            if (const QString sizes = measuredText(r.path); !sizes.isEmpty()) name += "<br>" + sizes;
        }
        rows.push_back({QString::number(o.tile), t ? toolId(*t) : QString(), name, detailsOf(o), speedOf(o),
                        t ? feedOf(o) : QString(), coolantText(d.job.machine, o).toHtmlEscaped(),
                        ready && t ? clockText(d.results[k].cuttingTime) : QString()});
    }
    if (!rows.empty()) out += heading(Text::tr("Operations")) + list({Text::tr("No."), Text::tr("Tool"), Text::tr("Operation"), Text::tr("Data"), Text::tr("Speed"), Text::tr("Feed"), Text::tr("Coolant"), Text::tr("Time")}, rows);
    if (!i.notes.trimmed().isEmpty()) out += heading(Text::tr("Notes")) + "<p>" + esc(i.notes) + "</p>\n";
    out += "<p class=\"dim\">" + Text::tr("The times are calculated. Dry run a new program first.") + "</p>\n";
    return out + "</body></html>\n";
}

namespace {
// Only the part of a picture where there is something.
QImage cropped(const QImage& from) {
    const QImage p = from.convertToFormat(QImage::Format_RGB32);
    QRect used;
    for (int y = 0; y < p.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(p.constScanLine(y));
        int first = 0, last = p.width() - 1;
        const auto blank = [&](int x) { return qRed(line[x]) > 250 && qGreen(line[x]) > 250 && qBlue(line[x]) > 250; };
        while (first <= last && blank(first)) ++first;
        while (last > first && blank(last)) --last;
        if (first <= last) used |= QRect(QPoint(first, y), QPoint(last, y));
    }
    return used.isEmpty() ? QImage() : from.copy(used.adjusted(-10, -10, 10, 10) & from.rect());
}
void onPaper(QTextDocument& page, const QString& html, QPrinter& p) {
    page.setHtml(html);
    page.setDocumentMargin(0);
    page.documentLayout()->setPaintDevice(&p);
    page.setPageSize(p.pageRect(QPrinter::DevicePixel).size());
    page.print(&p);
}
void a4(QPrinter& p) {
    p.setPageSize(QPageSize(QPageSize::A4));
    p.setPageMargins(QMarginsF(15, 15, 12, 15), QPageLayout::Millimeter);
}
} // namespace

QString saveReport(const QString& html, const QString& file) {
    if (file.endsWith(".pdf", Qt::CaseInsensitive)) {
        QPrinter p(QPrinter::HighResolution);
        p.setOutputFormat(QPrinter::PdfFormat);
        p.setOutputFileName(file);
        a4(p);
        if (QFileInfo::exists(file) && !QFile::remove(file)) return Text::tr("The file could not be written: %1").arg(file); // it can be open in another program
        QTextDocument page;
        onPaper(page, html, p);
        return QFileInfo(file).size() > 0 ? QString() : Text::tr("The file could not be written: %1").arg(file);
    }
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly) || f.write(html.toUtf8()) < 0 || !f.commit()) return Text::tr("The file could not be written: %1").arg(f.errorString());
    return {};
}

ReportPalette::ReportPalette(Document& doc, QWidget* owner) : Palette(tr("Job report"), owner, true), doc_(doc), page_(new QTextBrowser) {
    place({40, 120});
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto line = [&](const QString& label, QString JobInfo::* field, const char* name, const QString& hint = {}) {
        auto* e = new QLineEdit;
        e->setObjectName(name);
        e->setPlaceholderText(hint);
        form->addRow(label, e);
        fields_.push_back({field, e});
        connect(e, &QLineEdit::editingFinished, this, &ReportPalette::commit);
    };
    const auto box = [&](const QString& label, QString JobInfo::* field, const char* name, const QString& hint) {
        auto* e = new QPlainTextEdit;
        e->setObjectName(name);
        e->setPlaceholderText(hint);
        e->setTabChangesFocus(true);
        e->setMinimumHeight(70);
        e->installEventFilter(this);
        form->addRow(new QLabel(label));
        form->addRow(e);
        fields_.push_back({field, e});
    };
    line(tr("Customer"), &JobInfo::customer, "customer");
    line(tr("Order"), &JobInfo::order, "order");
    line(tr("Drawing"), &JobInfo::drawing, "drawing");
    line(tr("Revision"), &JobInfo::revision, "revision");
    line(tr("Quantity"), &JobInfo::quantity, "quantity");
    line(tr("Programmed by"), &JobInfo::programmer, "programmer");
    line(tr("Date"), &JobInfo::date, "date", QDate::currentDate().toString("dd.MM.yyyy")); // and that is what the report says
    box(tr("Clamping"), &JobInfo::clamping, "clamping", tr("Bored jaws, stops, pressure, how the part is turned round…"));
    box(tr("Notes"), &JobInfo::notes, "notes", tr("What the one at the machine must know"));
    withPicture_ = new QCheckBox(tr("Picture of the workspace"));
    withPicture_->setObjectName("picture");
    withPicture_->setChecked(true);
    setBalloon(withPicture_, "<b>" + tr("Picture of the workspace") + "</b><br>" + tr("As it is turned now, on a white background, and with room for the whole part. Turn it first."));
    connect(withPicture_, &QCheckBox::toggled, this, [this] { rebuild(true); });
    form->addRow(withPicture_);
    auto* left = new QWidget;
    auto* column = new QVBoxLayout(left);
    column->setContentsMargins(0, 0, 0, 0);
    column->addLayout(form, 1);
    auto* from = new QLabel(tr("The rest comes from the document, the chuck, the tools and the operations."));
    from->setWordWrap(true);
    setLook(from, "dim");
    column->addWidget(from);
    const auto button = [&](const QString& text, const char* name, const QString& help, auto f) {
        auto* b = new QPushButton(text);
        b->setObjectName(name);
        setBalloon(b, "<b>" + QString(text).remove("…") + "</b><br>" + help);
        connect(b, &QPushButton::clicked, this, [this, f] { commit(); rebuild(true); f(); });
        column->addWidget(b);
    };
    const auto save = [this](const QString& title, const QString& filter, const QString& ending) {
        if (!askFile) return;
        QString f = askFile(title, filter, doc_.state().setup.name + ending);
        if (f.isEmpty()) return;
        if (QFileInfo(f).suffix().isEmpty()) f += ending;
        if (const QString e = saveReport(html_, f); !e.isEmpty()) emit problem(e);
    };
    button(tr("Print…"), "print", tr("Sends the report to a printer."), [this] {
        QPrinter p(QPrinter::HighResolution);
        a4(p);
        QPrintDialog d(&p, this);
        if (d.exec() != QDialog::Accepted) return;
        QTextDocument page;
        onPaper(page, html_, p);
    });
    button(tr("Save as PDF…"), "pdf", tr("A file that looks the same everywhere, for printing later or sending."), [save] { save(tr("Save the job report"), "PDF (*.pdf)", ".pdf"); });
    button(tr("Save as web page…"), "html", tr("One file, with the picture in it, that opens in a browser."), [save] { save(tr("Save the job report"), "HTML (*.html)", ".html"); });
    left->setFixedWidth(300);
    page_->setOpenLinks(false);
    page_->setMinimumSize(560, 520);
    setLook(page_, "paper");
    auto* both = new QHBoxLayout;
    both->addWidget(left);
    both->addWidget(page_, 1);
    body()->addLayout(both, 1);
    resize(1000, 640);
}
void ReportPalette::commit() {
    JobInfo info = doc_.state().setup.info;
    for (const auto& [field, w] : fields_) {
        if (const auto* e = qobject_cast<QLineEdit*>(w)) info.*field = e->text().trimmed();
        else if (const auto* t = qobject_cast<QPlainTextEdit*>(w)) info.*field = t->toPlainText();
    }
    if (info != doc_.state().setup.info) doc_.edit(tr("Job report"), [&](State& s) { s.setup.info = info; });
}
void ReportPalette::refresh() {
    const JobInfo& info = doc_.state().setup.info;
    for (const auto& [field, w] : fields_) {
        const QString& now = info.*field;
        if (auto* e = qobject_cast<QLineEdit*>(w); e && e->text() != now && !(e->hasFocus() && e->isModified())) e->setText(now);
        if (auto* t = qobject_cast<QPlainTextEdit*>(w); t && t->toPlainText() != now && !t->hasFocus()) t->setPlainText(now);
    }
    if (isVisible()) rebuild();
}
void ReportPalette::showEvent(QShowEvent* e) { Palette::showEvent(e); picture_ = {}; later_ = false; refresh(); }
bool ReportPalette::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::FocusOut) QMetaObject::invokeMethod(this, &ReportPalette::commit, Qt::QueuedConnection);
    return Palette::eventFilter(o, e);
}
void ReportPalette::rebuild(bool newPicture) {
    if (!data) return;
    if (newPicture) later_ = false;
    if (!withPicture_->isChecked()) picture_ = {};
    else if (!later_ && (newPicture || picture_.isNull()) && photograph) picture_ = cropped(photograph());
    ReportData d = data();
    d.picture = picture_;
    const QString now = reportHtml(doc_.state(), d);
    if (now == html_) return;
    html_ = now;
    const int at = page_->verticalScrollBar()->value();
    page_->setHtml(html_);
    page_->document()->setDocumentMargin(18);
    page_->verticalScrollBar()->setValue(at);
}
