#include "dialogs.hpp"
#include "core/post.hpp"
#include "core/turning.hpp"
#include "editor.hpp"
#include "graphics_card.hpp"
#include "icons.hpp"
#include "measure_picture.hpp"
#include "mill_form.hpp"
#include "way_ui.hpp"
#include "theme.hpp"
#include "turn_picture.hpp"
#include "units.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <numbers>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QSettings>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QHeaderView>
#include <QTableWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <gp_Ax1.hxx>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };

QDoubleSpinBox* number(double v, double lo = -10000, double hi = 10000, const QString& unit = QStringLiteral(" mm"), int decimals = 3) {
    auto* b = unitBox(unit, decimals);
    b->setRange(lo, hi);
    b->setValue(v);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setAccelerated(true);
    return b;
}
QSpinBox* integer(int v, int lo, int hi) { auto* b = new WholeBox; b->setRange(lo, hi); b->setValue(v); return b; }
// What a field is for: what it measures, from where, and if it is on the radius or the diameter. It is its balloon and its name on hover.
template <class Box> Box* tells(Box* b, const QString& text) { b->setToolTip(text); return b; }
QCheckBox* check(const QString& text, bool on) { auto* c = new QCheckBox(text); c->setChecked(on); return c; }
QDialogButtonBox* buttons(QDialog* d, const QString& ok = {}) {
    auto* b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    if (!ok.isEmpty()) b->button(QDialogButtonBox::Ok)->setText(ok);
    QObject::connect(b, &QDialogButtonBox::accepted, d, &QDialog::accept);
    QObject::connect(b, &QDialogButtonBox::rejected, d, &QDialog::reject);
    return b;
}
// An optional limit: a tick box plus a number. `scale` turns radius into diameter.
struct Limit {
    QCheckBox* on; QDoubleSpinBox* box; double scale;
    Limit(const std::optional<double>& v, double k) : on(new QCheckBox), box(number(v.value_or(0) * k)), scale(k) {
        on->setChecked(v.has_value());
        box->setEnabled(v.has_value());
        box->setSpecialValueText(Text::tr("From the markers"));
        if (!v) box->setValue(box->minimum());
        QObject::connect(on, &QCheckBox::toggled, box, [b = box](bool yes) { if (yes && b->value() <= b->minimum()) b->setValue(0); b->setEnabled(yes); });
    }
    // While it is not ticked it shows what goes for it then, and a tick starts from that.
    void otherwise(const std::optional<double>& v, const QString& unknown) const {
        if (on->isChecked()) return;
        const QSignalBlocker quiet(box);
        box->setSpecialValueText(unknown);
        box->setValue(v ? *v * scale : box->minimum());
    }
    [[nodiscard]] QWidget* widget() const { return rowWidget({on, box}); }
    [[nodiscard]] std::optional<double> value() const { return on->isChecked() ? std::optional(box->value() / scale) : std::nullopt; }
    void set(double v) const { on->setChecked(true); box->setValue(v * scale); }
};
} // namespace

QWidget* rowWidget(const QList<QWidget*>& widgets) {
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    for (int i = 0; i < widgets.size(); ++i) l->addWidget(widgets[i], i + 1 == widgets.size() ? 1 : 0);
    return w;
}

std::optional<std::vector<double>> askNumbers(QWidget* parent, const QString& title, const std::vector<NumberField>& fields, const QString& note) {
    QDialog d(parent ? parent->window() : nullptr); // the form it was opened from can be made anew in the meantime
    d.setWindowTitle(title);
    auto* form = new QFormLayout(&d);
    if (!note.isEmpty()) { auto* l = new QLabel(note); l->setWordWrap(true); form->addRow(l); }
    std::vector<QDoubleSpinBox*> boxes;
    for (const NumberField& f : fields) { boxes.push_back(number(f.value, f.min, f.max, f.unit)); form->addRow(f.label, boxes.back()); }
    if (!boxes.empty()) { boxes.front()->setFocus(); boxes.front()->selectAll(); }
    form->addRow(buttons(&d));
    if (d.exec() != QDialog::Accepted) return {};
    std::vector<double> out;
    for (auto* b : boxes) { b->interpretText(); out.push_back(b->value()); }
    return out;
}

bool toolFits(Process p, const Tool& t) {
    if (p == Process::Holes) return t.kind == ToolKind::Drill || (t.milling() && !t.threadMill() && t.mill.form != MillForm::Slot && t.mill.form != MillForm::Dovetail && t.mill.form != MillForm::Lollipop);
    if (p == Process::MillContour) return t.milling() && !t.threadMill() && t.mill.form != MillForm::Tap && t.mill.form != MillForm::Reamer && t.mill.form != MillForm::BoringHead;
    if (clearsArea(p) || followsModel(p)) {
        if (p == Process::MillDynamic && (t.mill.form == MillForm::Face || t.mill.form == MillForm::HighFeed)) return false; // made for thin layers
        static constexpr std::array other{MillForm::Tap, MillForm::Reamer, MillForm::BoringHead, MillForm::Chamfer, MillForm::CornerRound, MillForm::Dovetail};
        return t.milling() && !t.threadMill() && std::ranges::find(other, t.mill.form) == other.end();
    }
    if (p == Process::MillThread) return t.threadMill();
    if (t.milling()) return false; // turning and drilling along the spindle
    const bool drill = t.kind == ToolKind::Drill;
    return p == Process::Thread ? t.threading() : p == Process::Drill ? drill : p == Process::CutOff ? t.kind == ToolKind::Groove : p == Process::Groove ? t.groove() : !t.threading() && !drill;
}

QString processName(Process p) {
    switch (p) {
    case Process::Rough: return Text::tr("Rough");
    case Process::Contour: return Text::tr("Contour");
    case Process::Groove: return Text::tr("Groove");
    case Process::Thread: return Text::tr("Thread");
    case Process::Drill: return Text::tr("Holes");
    case Process::CutOff: return Text::tr("Cut off");
    case Process::Code: return Text::tr("Add G-code");
    case Process::Transfer: return Text::tr("Utility");
    case Process::Holes: return Text::tr("Holes (mill)");
    case Process::MillContour: return Text::tr("Contour (mill)");
    case Process::MillRough: return Text::tr("Rough (mill)");
    case Process::MillThread: return Text::tr("Thread (mill)");
    case Process::MillDynamic: return Text::tr("Dynamic (mill)");
    case Process::Mill3D: return Text::tr("3D (mill)");
    }
    return {};
}
QString operationName(const Operation& o) { return processName(o.process) + (o.part == 1 ? " · " + Text::tr("before measuring") : o.part == 2 ? " · " + Text::tr("last cut") : QString()); }
QString measuredText(const Toolpath& path) {
    QStringList sizes;
    for (const double radius : path.measure) sizes << "Ø" + len(2 * radius);
    return sizes.isEmpty() ? QString() : Text::tr("To measure before the last cut: %1").arg(sizes.join(", "));
}
QString approachName(Approach a) { return a == Approach::Outside ? Text::tr("Outside (OD)") : a == Approach::Inside ? Text::tr("Inside (ID)") : Text::tr("Front face"); }
Approach approachFor(const Tool& t, Process p, Approach wanted) {
    if (t.facing()) return Approach::Face;
    if (t.inside()) return Approach::Inside;
    return wanted == Approach::Inside || (wanted == Approach::Face && t.groove() && p != Process::Contour) ? Approach::Outside : wanted;
}
QString toolKindName(ToolKind k) {
    switch (k) {
    case ToolKind::Outside: return Text::tr("Outside turning");
    case ToolKind::Inside: return Text::tr("Boring bar");
    case ToolKind::Groove: return Text::tr("Outside groove / cut off");
    case ToolKind::GrooveInside: return Text::tr("Inside groove");
    case ToolKind::GrooveFace: return Text::tr("Face groove");
    case ToolKind::Thread: return Text::tr("Outside thread");
    case ToolKind::ThreadInside: return Text::tr("Inside thread");
    case ToolKind::Drill: return Text::tr("Drill");
    case ToolKind::Mill: return Text::tr("Milling tool");
    }
    return {};
}

// Cautious starting values for coated carbide; the insert maker's table wins.
const std::vector<Material>& materials() {
    static std::vector<Material> m;
    m = {{Text::tr("Unalloyed steel"), 220, 260, 120, 90, 0.3, 7.85, 1600}, {Text::tr("Alloyed steel"), 180, 220, 100, 75, 0.3, 7.85, 1800}, {Text::tr("Tool steel"), 130, 160, 70, 55, 0.25, 7.8, 2000},
         {Text::tr("Stainless steel"), 130, 160, 80, 55, 0.25, 7.9, 2000}, {Text::tr("Cast iron"), 180, 220, 100, 85, 0.3, 7.2, 1150}, {Text::tr("Aluminium"), 500, 700, 200, 200, 0.3, 2.7, 700},
         {Text::tr("Brass and bronze"), 250, 320, 150, 120, 0.25, 8.5, 700}, {Text::tr("Titanium"), 50, 65, 35, 30, 0.2, 4.43, 1500}, {Text::tr("Heat-resistant alloy"), 35, 45, 25, 20, 0.2, 8.2, 2700}, {Text::tr("Plastic"), 300, 400, 150, 120, 0.25, 1.2, 150}};
    return m;
}
void suggest(Operation& op, int material) {
    const Material& m = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))];
    op.cuttingSpeed = op.process == Process::Contour ? m.finish : op.process == Process::Thread ? m.thread : op.process == Process::Drill ? m.drill : op.process == Process::Rough ? m.rough : m.rough * 0.6;
    op.feed = op.process == Process::Contour ? 0.12 : op.process == Process::Rough ? m.feed : op.process == Process::Drill ? 0.12 : 0.1;
}
double grooveLayer(GrooveRough r, double width) { return r == GrooveRough::Dynamic ? std::max(0.05, std::round(width * 15) / 100) : std::round(width * 5) / 10; }
int clearRpm(double speed, double diameter) { return static_cast<int>(std::min(4000.0, speed * 1000 / (std::numbers::pi * std::max(0.5, diameter))) + 1e-6); }
double centreFeed(const Tool& t) { return std::clamp(std::round(t.diameter * 2) / 100, 0.02, 0.12); } // the pilot is thin; an estimate
void easeFeed(Operation& op, const Tool& tool) {
    if (!tool.centre.empty()) return; // it has a feed of its own
    if (const double most = mostFeed(op, tool); most > 0) op.feed = std::min(op.feed, std::max(0.01, std::round(most * (tool.kind == ToolKind::Drill ? 150 : 600)) / 1000));
}

namespace {
// The stock and the finished part as the numbers describe them, with the measures of the form.
class StockPicture : public MeasurePicture {
public:
    std::function<SecondStock()> value;
    std::function<bool()> inch;
    bool mill{false};
    StockPicture() { setMinimumSize(300, 160); }
protected:
    void draw(QPainter& p) override {
        const SecondStock s = value();
        if (mill || s.block.on) return drawBlock(p, s);
        const QRectF room = QRectF(rect()).adjusted(52, 22, -44, -40); // round it is room for the measures
        const double total = s.face + s.length + s.back, k = std::min(room.width() / std::max(1.0, total), room.height() / std::max(1.0, s.diameter));
        const double right = room.center().x() + total * k / 2, mid = room.center().y(), z0 = right - s.face * k, back = right - total * k, half = s.diameter * k / 2, low = mid + half;
        p.setPen(QPen(kEdge, 1.5));
        p.setBrush(kMetal);
        p.drawRect(QRectF(back, mid - half, total * k, 2 * half));
        p.setPen(Qt::NoPen);
        p.setBrush(kPart);
        p.drawRect(QRectF(z0 - s.length * k, mid - half + 1, s.length * k, 2 * half - 2));
        if (s.bore > 0) { p.setBrush(theme().sky); p.drawRect(QRectF(back, mid - s.bore * k / 2, total * k, s.bore * k)); }
        p.setPen(QPen(theme().dim, 1, Qt::DashDotLine));
        p.drawLine(QPointF(back - 8, mid), QPointF(right + 8, mid));
        front(p, z0, mid - half, low);
        across(p, {back, low}, {back, mid - half}, 24, QStringLiteral("⌀") + mm(s.diameter), "stockDiameter");
        if (s.bore > 0) { const double x = z0 - s.length * k * 0.4; across(p, {x, mid + s.bore * k / 2}, {x, mid - s.bore * k / 2}, 0, QStringLiteral("⌀") + mm(s.bore), "stockBore"); }
        lengths(p, s, low, {back, back + s.back * k, z0, right}, 18);
    }
private:
    static inline const QColor kMetal{"#c4cdd5"}, kPart{"#8fb4d6"}, kEdge{"#33424f"};
    static QColor red() { return theme().dark ? theme().error : theme().error.lighter(160); } // the picture is dark in both themes
    [[nodiscard]] QString mm(double v) const { return len(v, inch && inch()); }
    void across(QPainter& p, QPointF a, QPointF b, double off, const QString& text, const QString& key) { if (QLineF(a, b).length() > 0.01) measure(p, a, b, off, text, key); } // nothing to show of what is 0
    void front(QPainter& p, double z, double high, double low) { p.setPen(QPen(red(), 2)); p.drawLine(QPointF(z, high - 6), QPointF(z, low + 6)); p.drawText(QPointF(z + 3, high - 7), "Z0"); }
    // Below the picture, one after the other: behind the part, the part, and in front of it.
    void lengths(QPainter& p, const SecondStock& s, double y, const std::array<double, 4>& z, double off) {
        across(p, {z[0], y}, {z[1], y}, -off, mm(s.back), "stockBack");
        across(p, {z[1], y}, {z[2], y}, -off, mm(s.length), "partLength");
        across(p, {z[2], y}, {z[3], y}, -off, mm(s.face), "stockFace");
    }
    // The stock along the spindle or from above on the left, and from the side on the right.
    void drawBlock(QPainter& p, const SecondStock& s) {
        Block b = mill ? s.block : s.block.centred();
        if (!s.block.on) { b.x = b.y = s.diameter; b = b.centred(); }
        const Box3 box = b.box(s.length, s.face, s.back);
        const double length = box.z1 - box.z0, round = mill ? b.x : b.corners(), gap = mill ? 38 : 26; // a lathe turns the corners too
        const double high = std::max({length * (mill ? 1 : 0), b.y, mill ? 0.0 : round}), wide = round + (mill ? b.x : length);
        const QRectF room = QRectF(rect()).adjusted(50, mill ? 12 : 24, -50, -40);
        const double k = std::min((room.width() - gap) / std::max(1.0, wide), room.height() / std::max(1.0, high)), mid = room.center().y();
        const double first = room.center().x() - (wide * k + gap) / 2;
        const QPen edge(kEdge, 1.5), zeroPen(red(), 2);
        p.setPen(edge);
        p.setBrush(kMetal);
        const QRectF top(first + (round - b.x) * k / 2, mid - b.y * k / 2, b.x * k, b.y * k);
        if (s.block.on) p.drawRect(top); else p.drawEllipse(top);
        p.setBrush(Qt::NoBrush);
        if (!mill) { p.setPen(QPen(theme().dim, 1, Qt::DashLine)); p.drawEllipse(top.center(), round * k / 2, round * k / 2); }
        if (!mill && s.bore > 0) { p.setPen(edge); p.setBrush(theme().sky); p.drawEllipse(top.center(), s.bore * k / 2, s.bore * k / 2); }
        const QPointF zero = top.bottomLeft() + QPointF(b.zeroX * k, -b.zeroY * k);
        p.setPen(zeroPen);
        p.drawLine(zero - QPointF(9, 0), zero + QPointF(9, 0));
        p.drawLine(zero - QPointF(0, 9), zero + QPointF(0, 9));
        if (s.block.on) {
            across(p, top.bottomLeft(), top.bottomRight(), -18 - (mill ? 0 : (round - b.y) * k / 2), mm(b.x), "blockX");
            across(p, top.bottomLeft(), top.topLeft(), 22 + (round - b.x) * k / 2, mm(b.y), "blockY");
        } else across(p, {top.left(), top.center().y()}, {top.right(), top.center().y()}, 0, QStringLiteral("⌀") + mm(s.diameter), "stockDiameter");
        // On a milling machine Z is up; on a lathe it is to the right.
        const double left = first + round * k + gap;
        const auto side = [&](double z0, double z1, const QColor& c) {
            p.setPen(c == kPart ? QPen(Qt::NoPen) : edge);
            p.setBrush(c);
            const double start = mid + length * k / 2;
            if (mill) p.drawRect(QRectF(left, start - (z1 - box.z0) * k, b.x * k, (z1 - z0) * k)); else p.drawRect(QRectF(left + (z0 - box.z0) * k, mid - b.y * k / 2, (z1 - z0) * k, b.y * k));
        };
        side(box.z0, box.z1, kMetal);
        side(box.z0 + s.back, box.z1 - s.face, kPart);
        if (!mill) {
            front(p, left - box.z0 * k, mid - b.y * k / 2, mid + b.y * k / 2);
            lengths(p, s, mid + b.y * k / 2, {left, left + s.back * k, left + (s.back + s.length) * k, left + length * k}, 18 + (round - b.y) * k / 2);
            return;
        }
        const auto up = [&](double z) { return QPointF(left + b.x * k, mid + length * k / 2 - z * k); };
        p.setPen(zeroPen);
        p.drawLine(QPointF(left - 5, up(-box.z0).y()), up(-box.z0) + QPointF(5, 0));
        p.drawText(QPointF(left - 23, up(-box.z0).y() + 4), "Z0");
        across(p, up(0), up(s.back), -24, mm(s.back), "stockBack");
        across(p, up(s.back), up(s.back + s.length), -24, mm(s.length), "partLength");
        across(p, up(s.back + s.length), up(length), -24, mm(s.face), "stockFace");
    }
};
// The lines that send the tool home, just as the post writes them: it makes a program without operations.
QString homeCodeOf(const QString& post, const Home& home, bool inch) {
    QFile f(postDir() + "/" + post);
    if (!f.open(QIODevice::ReadOnly)) return {};
    Job job;
    job.home = home;
    job.inch = inch;
    const auto made = runPost(f.readAll().toStdString(), post.toStdString(), job, {});
    QStringList lines;
    for (const QString& l : QString::fromStdString(made ? made->text : std::string()).remove('\r').split('\n')) {
        if (l.contains("G53")) lines << l;
        else if (!lines.isEmpty()) break;
    }
    return lines.join('\n');
}
} // namespace

Sheet<Setup> setupEditor(const Setup& s, const QStringList& posts, const FileButtons& files, const Machine& machine, const StockOf& stock, const std::array<StockInfo, 2>& info) {
    auto* w = new QWidget;
    auto* all = new QVBoxLayout(w);
    all->setContentsMargins(0, 0, 0, 0);
    auto* top = new QTabWidget;
    auto* general = new QWidget;
    auto* gl = new QHBoxLayout(general);
    auto* gf = new QFormLayout;
    auto* name = new QLineEdit(s.name);
    auto* prog = integer(s.programNumber, 1, 99999999);
    auto* post = new QComboBox;
    post->addItems(posts);
    auto* mdd = new QComboBox;
    mdd->setObjectName("mddFile");
    mdd->addItems(machineFiles());
    // One that is not here is still shown, so that opening the document does not change the part.
    for (const auto& [box, now] : {std::pair{post, s.post}, {mdd, s.machine}}) { if (box->findText(now) < 0) box->addItem(now); box->setCurrentText(now); }
    QObject::connect(mdd, &QComboBox::currentTextChanged, post, [post](const QString& file) { // the post comes with the machine
        const auto m = loadMachine(file);
        if (!m || m->post.empty()) return;
        if (const int i = post->findText(QString::fromStdString(m->post)); i >= 0) post->setCurrentIndex(i);
    });
    auto* material = new QComboBox;
    for (const Material& m : materials()) material->addItem(m.name);
    material->setCurrentIndex(s.material);
    gf->addRow(Text::tr("Part name"), name);
    gf->addRow(Text::tr("Program number"), prog);
    gf->addRow(Text::tr("Machine (MDD)"), mdd);
    gf->addRow(Text::tr("Post processor"), post);
    gf->addRow(Text::tr("Material"), material);
    auto* unit = new QComboBox;
    unit->setObjectName("unit");
    unit->addItems({Text::tr("Millimetres"), Text::tr("Inches")});
    unit->setCurrentIndex(s.inch);
    unit->setToolTip(Text::tr("What lengths, feeds and speeds are shown and typed in, and what the program for the machine is written in: G21 or G20. The part keeps its size. A tool has a unit of its own; new ones get this one."));
    QObject::connect(unit, &QComboBox::currentIndexChanged, w, [w](int i) { showUnits(w, i == 1); });
    gf->addRow(Text::tr("Unit"), unit);
    gl->addLayout(gf, 1);
    auto* fb = new QVBoxLayout;
    const auto file = [&](const QString& t, const std::function<void()>& f) { auto* b = new QPushButton(t); QObject::connect(b, &QPushButton::clicked, w, [f] { if (f) f(); }); fb->addWidget(b); };
    file(Text::tr("New…"), files.create); file(Text::tr("Open…"), files.open); file(Text::tr("Close"), files.close); file(Text::tr("Save"), files.save); file(Text::tr("Save as…"), files.saveAs); file(Text::tr("Save copy"), files.saveCopy);
    fb->addSpacing(8);
    file(Text::tr("Edit MDD…"), files.machine); file(Text::tr("New machine…"), files.newMachine);
    fb->addStretch(1);
    gl->addLayout(fb);
    top->addTab(general, Text::tr("General"));
    auto* comment = new QPlainTextEdit(s.comment);
    comment->setPlaceholderText(Text::tr("Shown when the part is opened, and written at the start of the program."));
    top->addTab(comment, Text::tr("Comments"));
    auto* prefs = new QWidget;
    auto* pf = new QFormLayout(prefs);
    auto* tolerance = number(s.tolerance, 0.001, 1);
    pf->addRow(Text::tr("Tolerance for curves from models"), tolerance);
    QComboBox* cutter = nullptr;
    if (machine.mills()) {
        cutter = new QComboBox;
        cutter->setObjectName("cutterCentre");
        cutter->addItems({Text::tr("Edge of the cutter"), Text::tr("Centre of the cutter")});
        cutter->setCurrentIndex(s.cutterCentre);
        cutter->setToolTip(Text::tr("What the numbers in the program are for in milling, when cutter compensation (G41 or G42) is on. It counts for the whole part."));
        auto* about = new QLabel;
        about->setObjectName("cutterNote");
        about->setWordWrap(true);
        const auto explain = [about](int i) {
            about->setText(i ? Text::tr("With G41 and G42 the program has the path of the centre. The tool table of the machine must have only the difference from the programmed radius: 0 for a cutter of the right size.")
                             : Text::tr("With G41 and G42 the program has the shape itself. The tool table of the machine must have the whole radius of the cutter."));
        };
        explain(s.cutterCentre);
        QObject::connect(cutter, &QComboBox::currentIndexChanged, about, explain);
        pf->addRow(Text::tr("Milling is programmed to"), cutter);
        pf->addRow(about);
    }
    top->addTab(prefs, Text::tr("Machining preferences"));
    all->addWidget(top);

    auto* bottom = new QTabWidget;
    auto* space = new QWidget;
    auto* grid = new QGridLayout(space);
    // One page for each spindle. The numbers of the main spindle are part of the setup itself.
    struct Page { QCheckBox *on{nullptr}, *follow{nullptr}; QDoubleSpinBox *dia{nullptr}, *bore{nullptr}, *face{nullptr}, *back{nullptr}, *len{nullptr};
        QComboBox *shape{nullptr}, *zeroX{nullptr}, *zeroY{nullptr}, *zeroZ{nullptr}; QDoubleSpinBox *x{nullptr}, *y{nullptr}, *ownX{nullptr}, *ownY{nullptr};
        [[nodiscard]] Block block() const {
            const auto from = [](const QComboBox* c, const QDoubleSpinBox* own, double size) { return c && c->currentIndex() == 3 ? own->value() : c ? size * c->currentIndex() / 2 : size / 2; };
            return {shape->currentIndex() == 1, x->value(), y->value(), from(zeroX, ownX, x->value()), from(zeroY, ownY, y->value()), zeroZ && zeroZ->currentIndex() == 1};
        }
    };
    const bool turns = machine.turns();
    std::array<Page, 2> pages;
    auto* stack = new QStackedWidget;
    auto* cf = new QFormLayout;
    auto* choice = new QHBoxLayout;
    grid->addLayout(choice, 0, 0, 1, 2);
    grid->addWidget(stack, 1, 0);
    const std::array<SecondStock, 2> sizes{SecondStock{true, s.stockDiameter, s.stockBore, s.faceAllowance, s.backAllowance, s.partLength, s.ownLength, s.block}, s.second};
    for (std::size_t k = 0; k < (machine.spindles > 1 ? 2u : 1u); ++k) {
        const SecondStock& v = sizes[k];
        Page& p = pages[k];
        const QString id = QString::number(k);
        auto* pick = new QRadioButton(k ? Text::tr("Second spindle") : Text::tr("Main spindle"));
        pick->setObjectName("stockSpindle" + id);
        pick->setChecked(k == 0);
        QObject::connect(pick, &QRadioButton::toggled, stack, [stack, k](bool on) { if (on) stack->setCurrentIndex(static_cast<int>(k)); });
        if (machine.spindles > 1) choice->addWidget(pick); else { pick->setParent(w); pick->hide(); }
        auto* page = new QWidget;
        auto* sf = new QFormLayout(page);
        sf->setContentsMargins(0, 0, 0, 0);
        auto* picture = new StockPicture;
        sf->addRow(picture);
        const auto field = [&](const char* key, double value, double lo) { auto* b = number(value, lo); b->setObjectName(key + id); return b; };
        p.dia = field("stockDiameter", v.diameter, 0.1); p.bore = field("stockBore", v.bore, 0); p.face = field("stockFace", v.face, 0); p.back = field("stockBack", v.back, 0); p.len = field("partLength", v.length, 0.1);
        takes(p.dia, Takes::Diameter);
        takes(p.bore, Takes::Diameter);
        if (k) {
            p.on = new QCheckBox(Text::tr("A stock of its own in this spindle"));
            p.on->setObjectName("ownStock");
            p.on->setChecked(v.on);
            p.on->setToolTip(Text::tr("Off: the second spindle gets the part from the main spindle, with Utility or by hand."));
            sf->addRow(p.on);
        }
        picture->mill = !turns;
        p.shape = new QComboBox;
        p.shape->setObjectName("stockShape" + id);
        p.shape->addItems({Text::tr("Round"), Text::tr("Rectangular")});
        p.shape->setCurrentIndex(v.block.on);
        p.x = field("blockX", v.block.x, 0.1);
        p.y = field("blockY", v.block.y, 0.1);
        auto* corners = new QLabel;
        corners->setWordWrap(true);
        corners->setObjectName("corners" + id);
        const auto zero = [&](const char* key, double at, double size) {
            auto* c = new QComboBox;
            c->setObjectName(key + id);
            for (int i = 0; i < 3; ++i) c->addItem(QString());
            c->addItem(Text::tr("Own distance"));
            auto* own = field((std::string(key) + "Own").c_str(), at, -10000);
            int now = 3;
            for (int i = 0; i < 3; ++i) if (std::abs(at - size * i / 2) < 1e-6) now = i;
            c->setCurrentIndex(now);
            own->setEnabled(now == 3);
            QObject::connect(c, &QComboBox::currentIndexChanged, own, [own](int i) { own->setEnabled(i == 3); });
            return std::pair{c, own};
        };
        sf->addRow(Text::tr("Stock"), p.shape);
        sf->addRow(turns ? Text::tr("Stock diameter") : Text::tr("Stock diameter, the zero point in the middle"), p.dia);
        sf->addRow(turns ? Text::tr("Width") : Text::tr("Length in X"), p.x);
        sf->addRow(turns ? Text::tr("Height") : Text::tr("Width in Y"), p.y);
        if (turns) sf->addRow(corners); else corners->setParent(page), corners->hide();
        if (!turns) {
            std::tie(p.zeroX, p.ownX) = zero("zeroX", v.block.zeroX, v.block.x);
            std::tie(p.zeroY, p.ownY) = zero("zeroY", v.block.zeroY, v.block.y);
            const QStringList inX{Text::tr("Left side"), Text::tr("In the middle"), Text::tr("Right side")}, inY{Text::tr("Front side"), Text::tr("In the middle"), Text::tr("Back side")};
            for (int i = 0; i < 3; ++i) { p.zeroX->setItemText(i, inX[i]); p.zeroY->setItemText(i, inY[i]); }
            p.zeroZ = new QComboBox;
            p.zeroZ->setObjectName("zeroZ" + id);
            p.zeroZ->addItems({Text::tr("Top of the finished part"), Text::tr("Underside of the finished part")});
            p.zeroZ->setCurrentIndex(v.block.zeroBelow);
            cf->addRow(Text::tr("X0"), rowWidget({p.zeroX, p.ownX}));
            cf->addRow(Text::tr("Y0"), rowWidget({p.zeroY, p.ownY}));
            cf->addRow(Text::tr("Z0"), p.zeroZ);
        }
        sf->addRow(Text::tr("Stock hole diameter"), p.bore);
        sf->addRow(turns ? Text::tr("Stock in front of Z0 (Z+)") : Text::tr("Stock above the part"), p.face);
        sf->addRow(turns ? Text::tr("Part length") : Text::tr("Height of the part"), p.len);
        sf->setRowVisible(p.bore, turns);
        const auto look = [sf, cf, p, turns, corners] {
            const bool block = p.shape->currentIndex() == 1;
            sf->setRowVisible(p.dia, !block);
            for (QWidget* b : {p.x, p.y}) sf->setRowVisible(b, block);
            if (turns) { sf->setRowVisible(corners, block); corners->setText(Text::tr("Turning starts outside the corners, at ⌀%1.").arg(lenUnit(p.block().corners()))); }
            else { for (QWidget* b : {p.zeroX, p.zeroY}) cf->setRowVisible(b->parentWidget(), block); cf->setRowVisible(p.zeroZ, block); }
        };
        QObject::connect(p.shape, &QComboBox::currentIndexChanged, page, look);
        for (auto* b : {p.x, p.y}) QObject::connect(b, &QDoubleSpinBox::valueChanged, page, look);
        look();
        if (info[k].part) { // a typed length counts; the tick goes back to the length of the part
            p.follow = new QCheckBox(Text::tr("Follows the finished part (%1)").arg(lenUnit(info[k].partLength)));
            p.follow->setObjectName("followPart" + id);
            p.follow->setChecked(!v.ownLength);
            sf->addRow(QString(), p.follow);
            QObject::connect(p.len, &QDoubleSpinBox::valueChanged, p.follow, [f = p.follow] { f->setChecked(false); });
            QObject::connect(p.follow, &QCheckBox::toggled, p.len, [len = p.len, l = info[k].partLength](bool on) { if (on) { const QSignalBlocker block(len); len->setValue(l); } });
        }
        sf->addRow(turns ? Text::tr("Stock behind the part") : Text::tr("Stock below the part"), p.back);
        std::vector<QWidget*> size{p.dia, p.bore, p.face, p.back, p.shape, p.x, p.y};
        if (!turns) for (QWidget* b : {p.zeroX->parentWidget(), p.zeroY->parentWidget(), static_cast<QWidget*>(p.zeroZ)}) size.push_back(b);
        if (!turns && info[k].size && info[k].stock.isEmpty()) {
            auto* measure = new QPushButton(Text::tr("Around the finished part…"));
            measure->setObjectName("aroundPart" + id);
            measure->setToolTip(Text::tr("A rectangular stock with the measures of the finished part and an allowance on every side"));
            QObject::connect(measure, &QPushButton::clicked, page, [w, p, part = *info[k].size] {
                const QPointer<QWidget> alive(w);
                const auto extra = askNumbers(w, Text::tr("Around the finished part"), {{Text::tr("On every side"), 2, 0, 1000}, {Text::tr("Stock above the part"), 1, 0, 1000}, {Text::tr("Stock below the part"), 0, 0, 1000}});
                if (!extra || !alive) return;
                const double side = (*extra)[0];
                p.shape->setCurrentIndex(1);
                p.x->setValue(part.x1 - part.x0 + 2 * side);
                p.y->setValue(part.y1 - part.y0 + 2 * side);
                for (auto* c : {p.zeroX, p.zeroY}) c->setCurrentIndex(3);
                p.ownX->setValue(side - part.x0);
                p.ownY->setValue(side - part.y0);
                p.face->setValue((*extra)[1]);
                p.back->setValue((*extra)[2]);
                p.len->setValue(part.z1 - part.z0);
                const bool below = std::abs(part.z0) < std::abs(part.z1);
                p.zeroZ->setCurrentIndex(below);
                if (std::abs(below ? part.z0 : part.z1) > 0.001) QMessageBox::information(w, "NordCAM", Text::tr("The top or the underside of the finished part should be at Z0. Move the model, or the stock will not lie around it."));
            });
            sf->addRow(measure);
        }
        if (!info[k].stock.isEmpty()) { // the numbers do nothing then, so they are not open
            auto* why = new QLabel(Text::tr("The stock is %1, so its measures are taken from there.").arg(info[k].stock.toHtmlEscaped()));
            why->setWordWrap(true);
            sf->insertRow(1, why);
            auto* numbers = new QPushButton(Text::tr("Use the numbers here instead"));
            numbers->setObjectName("useNumbers" + id);
            QObject::connect(numbers, &QPushButton::clicked, w, [f = info[k].useNumbers] { if (f) f(); });
            sf->insertRow(2, numbers);
            for (auto* b : size) b->setEnabled(false);
            if (p.on) p.on->setEnabled(false);
        } else if (p.on) {
            const auto enable = [size, p](bool on) { for (auto* b : size) b->setEnabled(on); p.len->setEnabled(on); if (p.follow) p.follow->setEnabled(on); };
            QObject::connect(p.on, &QCheckBox::toggled, page, enable);
            enable(v.on);
        }
        picture->value = [p] { return SecondStock{true, p.dia->value(), p.bore->value(), p.face->value(), p.back->value(), p.len->value(), false, p.block()}; };
        picture->inch = [unit] { return unit->currentIndex() == 1; };
        for (const auto& [b, key] : {std::pair{p.dia, "stockDiameter"}, {p.bore, "stockBore"}, {p.face, "stockFace"}, {p.back, "stockBack"}, {p.len, "partLength"}, {p.x, "blockX"}, {p.y, "blockY"}}) picture->explains(b, key);
        // What to cut off the bar. The numbers say nothing when the stock comes from somewhere else.
        auto* cut = new QLabel;
        cut->setObjectName("cutStock" + id);
        cut->setWordWrap(true);
        sf->addRow(cut);
        const auto weigh = [=, mill = !turns, typed = info[k].stock.isEmpty(), v = picture->value] {
            const SecondStock n = v();
            const bool in = unit->currentIndex() == 1;
            const double length = n.face + n.length + n.back, hole = mill ? 0 : std::numbers::pi * n.bore * n.bore / 4, area = (n.block.on ? n.block.x * n.block.y : std::numbers::pi * n.diameter * n.diameter / 4) - hole;
            const double kilos = std::max(0.0, area) * length / 1000 * materials()[static_cast<std::size_t>(std::max(0, material->currentIndex()))].density / 1000;
            const QString weight = num(kilos, kilos < 10 ? 2 : 1), lengthText = len(length, in) + (in ? " in" : " mm");
            cut->setText(mill && n.block.on ? Text::tr("The stock is %1 × %2 × %3, about %4 kg.").arg(len(n.block.x, in), len(n.block.y, in), lengthText, weight) : Text::tr("Cut the stock %1, about %2 kg.").arg(lengthText, weight));
            sf->setRowVisible(cut, typed && (!p.on || p.on->isChecked()));
            picture->update();
        };
        for (auto* c : {p.shape, p.zeroX, p.zeroY, p.zeroZ, material, unit}) if (c) QObject::connect(c, &QComboBox::currentIndexChanged, picture, weigh);
        for (auto* b : {p.x, p.y, p.ownX, p.ownY, p.dia, p.bore, p.face, p.back, p.len}) if (b) QObject::connect(b, &QDoubleSpinBox::valueChanged, picture, weigh);
        for (auto* c : {p.follow, p.on}) if (c) QObject::connect(c, &QCheckBox::toggled, picture, weigh);
        weigh();
        stack->addWidget(page);
    }
    choice->addStretch(1);
    auto* diameters = new QComboBox;
    diameters->addItems({Text::tr("Diameter"), Text::tr("Radius")});
    diameters->setCurrentIndex(s.diameters ? 0 : 1);
    auto* clearance = number(s.clearance, 0.1, 100);
    cf->addRow(Text::tr("Show X as"), diameters);
    cf->setRowVisible(diameters, turns);
    cf->addRow(Text::tr("Clearance for new processes"), clearance);
    auto* note = new QLabel(turns ? Text::tr("Z0 is the finished front face, and the part lies in negative Z. Rapid moves start outside the stock that is left at that moment.")
                                  : Text::tr("The zero point here is the one the operator sets on the machine (G54). X is to the right, Y is away from you, and Z is up."));
    note->setWordWrap(true);
    cf->addRow(note);
    grid->addLayout(cf, 1, 1);
    bottom->addTab(space, Text::tr("Workspace"));
    auto* chucks = new QWidget;
    auto* cl = new QVBoxLayout(chucks);
    Sheet<std::array<Chucking, 2>> chucking{nullptr, [old = s.chucking] { return old; }};
    if (turns) {
        chucking = chuckEditor(s.chucking, machine, stock);
        QObject::connect(unit, &QComboBox::currentIndexChanged, chucks, [again = chucking.again] { again(); });
        cl->addWidget(chucking.widget);
        bottom->addTab(chucks, Text::tr("Chuck and jaws"));
    } else delete chucks;
    auto* homeTab = new QWidget;
    auto* hf = new QFormLayout(homeTab);
    const auto axis = [&](const char* id, bool on, double v) {
        auto* c = new QCheckBox;
        c->setObjectName(QByteArray(id) + "On");
        auto* b = number(v);
        b->setObjectName(id);
        c->setChecked(on);
        b->setEnabled(on);
        QObject::connect(c, &QCheckBox::toggled, b, &QWidget::setEnabled);
        return std::pair{c, b};
    };
    const auto [homeXOn, homeX] = axis("homeX", s.home.xOn, s.home.x);
    const auto [homeZOn, homeZ] = axis("homeZ", s.home.zOn, s.home.z);
    hf->addRow(Text::tr("Own home position in X"), rowWidget({homeXOn, homeX}));
    hf->addRow(Text::tr("Own home position in Z"), rowWidget({homeZOn, homeZ}));
    auto* homeNote = new QLabel(Text::tr("Off: the tool goes to the normal home position of the machine. On: it goes to the value, which is written after G53 as it stands, in machine coordinates. It is used at the start of the program and after every tool, so the tool must be able to change there. X moves before Z."));
    homeNote->setWordWrap(true);
    hf->addRow(homeNote);
    auto* homeCode = new QLabel;
    homeCode->setObjectName("homeCode");
    homeCode->setFont(codeFont());
    homeCode->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* homeFar = new QLabel;
    homeFar->setObjectName("homeTravel");
    homeFar->setWordWrap(true);
    setLook(homeFar, "warning");
    hf->addRow(Text::tr("In the program"), homeCode);
    hf->addRow(homeFar);
    for (const auto& b : {homeX, homeZ}) b->setToolTip(Text::tr("Move the tool to the place by hand, and read the number off the screen of the machine where it shows the machine coordinates. Type it with its sign."));
    const auto showHome = [=, travel = machine.travel] {
        const bool in = unit->currentIndex() == 1;
        const QString code = homeCodeOf(post->currentText(), {homeXOn->isChecked(), homeZOn->isChecked(), homeX->value(), homeZ->value()}, in);
        homeCode->setText(code);
        hf->setRowVisible(homeCode, !code.isEmpty());
        // Which way the axes count is for the user to know, so only the size of the number is looked at.
        QStringList beyond;
        for (const auto& [tick, box, letter, most] : {std::tuple{homeXOn, homeX, "X", travel[0]}, {homeZOn, homeZ, "Z", travel[2]}})
            if (tick->isChecked() && most > 0 && std::abs(box->value()) > most + 1e-6) beyond << Text::tr("%1 is farther than the machine can move. The travel in %1 is %2 in the machine definition (MDD).").arg(QLatin1String(letter), len(most, in) + (in ? " in" : " mm"));
        if (!beyond.isEmpty()) beyond << Text::tr("Check the number and its sign on the machine.");
        homeFar->setText(beyond.join(' '));
        hf->setRowVisible(homeFar, !beyond.isEmpty());
    };
    for (QCheckBox* c : {homeXOn, homeZOn}) QObject::connect(c, &QCheckBox::toggled, homeCode, showHome);
    for (QDoubleSpinBox* b : {homeX, homeZ}) QObject::connect(b, &QDoubleSpinBox::valueChanged, homeCode, showHome);
    for (QComboBox* c : {post, unit}) QObject::connect(c, &QComboBox::currentIndexChanged, homeCode, showHome);
    showHome();
    if (turns) bottom->addTab(homeTab, Text::tr("Home position")); else { homeTab->setParent(w); homeTab->hide(); }
    bottom->setObjectName("setupTabs");
    all->addWidget(bottom);
    const auto read = [=] {
        Setup n = s;
        n.inch = unit->currentIndex() == 1;
        if (!name->text().trimmed().isEmpty()) n.name = name->text().trimmed();
        const auto sizeOf = [](const Page& p, bool own) {
            return SecondStock{p.on && p.on->isChecked(), p.dia->value(), std::min(p.bore->value(), (p.shape->currentIndex() ? std::min(p.x->value(), p.y->value()) : p.dia->value()) - 0.1), p.face->value(), p.back->value(), p.len->value(), p.follow ? !p.follow->isChecked() : own, p.block()};
        };
        const SecondStock one = sizeOf(pages[0], s.ownLength);
        n.block = one.block;
        if (cutter) n.cutterCentre = cutter->currentIndex() == 1;
        n.stockDiameter = one.diameter; n.stockBore = one.bore; n.faceAllowance = one.face; n.backAllowance = one.back; n.partLength = one.length; n.ownLength = one.ownLength;
        if (pages[1].dia) n.second = sizeOf(pages[1], s.second.ownLength);
        n.programNumber = prog->value(); n.post = post->currentText(); n.machine = mdd->currentText(); n.comment = comment->toPlainText(); n.material = material->currentIndex();
        n.diameters = diameters->currentIndex() == 0; n.clearance = clearance->value(); n.tolerance = tolerance->value();
        n.chucking = chucking.read();
        n.home = {homeXOn->isChecked(), homeZOn->isChecked(), homeX->value(), homeZ->value()};
        return n;
    };
    return {w, read};
}

namespace {
// A tick box for every coolant the machine has; gives back what is chosen.
std::function<std::vector<CoolantUse>()> coolantRows(QFormLayout* g4, const Machine& machine, const Operation& op) {
    struct Row { std::string id; QCheckBox* on; QComboBox* level; };
    std::vector<Row> coolants;
    for (const CoolantType& t : machine.coolants) {
        const auto use = std::ranges::find(op.coolants, t.id, &CoolantUse::id);
        const bool used = use != op.coolants.end();
        Row r{t.id, check(coreText(t.name) + "  " + QString::fromStdString(t.code), used), nullptr};
        if (t.levels.empty()) g4->addRow(r.on);
        else {
            r.level = new QComboBox;
            r.level->addItem(Text::tr("No pressure code"), QString());
            for (const CoolantLevel& l : t.levels) r.level->addItem(QString::fromStdString(l.name + "  " + l.code), QString::fromStdString(l.name));
            r.level->setCurrentIndex(std::max(0, r.level->findData(QString::fromStdString(used ? use->level : t.standardLevel))));
            r.level->setEnabled(used);
            r.on->setMinimumHeight(r.level->sizeHint().height()); // the text stands level with the list
            QObject::connect(r.on, &QCheckBox::toggled, r.level, &QWidget::setEnabled);
            g4->addRow(r.on, r.level);
        }
        r.on->setObjectName("coolant_" + QString::fromStdString(t.id));
        if (r.level) r.level->setObjectName("pressure_" + QString::fromStdString(t.id));
        coolants.push_back(r);
    }
    return [coolants] {
        std::vector<CoolantUse> out;
        for (const Row& r : coolants) if (r.on->isChecked()) out.push_back({r.id, r.level ? r.level->currentData().toString().toStdString() : std::string()});
        return out;
    };
}
} // namespace

QString limitText(const RpmLimit& limit) {
    const QString n = num(limit.rpm, 0);
    switch (limit.by) {
    case RpmLimit::By::Spindle: return Text::tr("The spindle turns %1 rpm at most (MDD).").arg(n);
    case RpmLimit::By::Chuck: return Text::tr("The chuck is made for %1 rpm at most (MDD).").arg(n);
    case RpmLimit::By::Clamping: return Text::tr("This clamping may turn %1 rpm at most (document).").arg(n);
    default: return Text::tr("No largest speed is known here, so the speed is not checked.");
    }
}
Sheet<Operation> operationEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const PickLimits& pick, const TransferAt& transferAt, const MillAt& mill, const std::function<RpmLimit(Side)>& limits, const ShapeNow& shapeNow) {
    if (clearsArea(op.process)) return roughEditor(op, tools, machine, material, mill, [&](QFormLayout* form) { return coolantRows(form, machine, op); });
    if (followsModel(op.process)) return surfaceEditor(op, tools, machine, material, mill, [&](QFormLayout* form) { return coolantRows(form, machine, op); });
    if (op.process == Process::MillContour) return contourEditor(op, tools, machine, material, mill, [&](QFormLayout* form) { return coolantRows(form, machine, op); });
    if (op.process == Process::MillThread) return threadMillEditor(op, tools, machine, material, mill, [&](QFormLayout* form) { return coolantRows(form, machine, op); });
    if (mills(op.process)) return millEditor(op, tools, machine, material, mill, [&](QFormLayout* form) { return coolantRows(form, machine, op); });
    auto* w = new QWidget;
    auto* outer = new QVBoxLayout(w);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* columns = new QHBoxLayout;
    outer->addLayout(columns);
    auto *left = new QVBoxLayout, *right = new QVBoxLayout; // the process itself, and everything else beside it
    columns->addLayout(left);
    columns->addLayout(right);
    const auto group = [&](const QString& title) { auto* g = new QGroupBox(title); auto* f = new QFormLayout(g); (left->count() ? right : left)->addWidget(g); return f; };

    auto* comment = new QLineEdit(QString::fromStdString(op.comment));
    auto* side = new QComboBox;
    side->addItems({Text::tr("Main spindle"), Text::tr("Second spindle")});
    side->setCurrentIndex(static_cast<int>(op.side));
    if (machine.spindles < 2 && op.side == Side::Main) side->removeItem(1);

    if (op.process == Process::Code) {
        auto* f = group(Text::tr("Add G-code"));
        f->addRow(Text::tr("Comment"), comment);
        auto* code = new QPlainTextEdit(QString::fromStdString(op.code));
        code->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        code->setMinimumSize(420, 240);
        code->setPlaceholderText("G65 P7002 W-1523.5889 B30");
        f->addRow(code);
        return {w, [=] { Operation n = op; n.comment = comment->text().toStdString(); n.code = code->toPlainText().toStdString(); return n; }};
    }

    if (op.process == Process::Transfer) {
        auto* f = group(Text::tr("Transfer the part"));
        auto* way = new QComboBox;
        way->setObjectName("way");
        way->addItems({Text::tr("From the main to the second spindle"), Text::tr("From the second to the main spindle")});
        way->setCurrentIndex(static_cast<int>(op.side));
        f->addRow(Text::tr("Direction"), way);
        f->addRow(Text::tr("Comment"), comment);
        const Limit at(op.transferW, 1);
        at.otherwise({}, Text::tr("Not given"));
        at.on->setObjectName("transferWOn");
        at.box->setObjectName("transferW");
        auto* press = number(op.pressDistance, 0.1, 100), *feed = number(op.pressFeed, 1, 1000, Text::tr(" mm/min")), *thrust = number(op.thrust, 0, 100, " %", 0);
        press->setObjectName("press");
        auto* best = new QPushButton(Text::tr("Suggest from the chucks"));
        best->setObjectName("suggest");
        best->setEnabled(static_cast<bool>(transferAt));
        auto* result = new QLabel(Text::tr("W is the machine position of the second spindle where the pressing starts. Measure it on the machine; the suggestion only knows the measures in the document and the MDD."));
        result->setWordWrap(true);
        result->setMinimumWidth(380);
        tells(at.box, Text::tr("The machine position of the second spindle where it goes from rapid to the pressing feed."));
        tells(press, Text::tr("How far the second spindle goes on from W at most. It stops earlier when its jaws meet the part."));
        tells(feed, Text::tr("The feed of the second spindle while it presses."));
        tells(thrust, Text::tr("How hard the second spindle presses, as a part of what it can. 0 leaves it to the machine, and nothing is written in the program."));
        f->addRow(Text::tr("Start of pressing, W"), at.widget());
        f->addRow(best);
        f->addRow(Text::tr("Pressing distance, at most"), press);
        f->addRow(Text::tr("Pressing feed"), feed);
        f->addRow(Text::tr("Thrust (0 = not written)"), thrust);
        f->addRow(result);
        auto* hold = check(Text::tr("Keep both chucks closed for a cut-off"), op.keepHold);
        hold->setObjectName("keepHold");
        hold->setToolTip(Text::tr("The next operation has to be a cut-off on the spindle that gives the part. The spindles turn together while it cuts, and the second spindle goes home with the piece afterwards. Not tried on the machine: check the codes for spindle synchronisation in its M code list."));
        f->addRow(hold);
        auto* g = group(Text::tr("Angle of the spindles"));
        auto* orient = check(Text::tr("Turn both spindles to an angle first"), op.orient);
        orient->setObjectName("orient");
        const QString deg = QStringLiteral("°");
        auto* c1 = number(op.mainAngle, -360, 360, deg), *c2 = number(op.secondAngle, -360, 360, deg);
        g->addRow(orient);
        tells(c1, Text::tr("The angle the main spindle turns to before the other chuck takes the part."));
        tells(c2, Text::tr("The angle the second spindle turns to before it takes the part. It decides where its jaws meet the part."));
        g->addRow(Text::tr("C of the main spindle"), c1);
        g->addRow(Text::tr("C of the second spindle"), c2);
        for (auto* b : {c1, c2}) { b->setEnabled(op.orient); QObject::connect(orient, &QCheckBox::toggled, b, &QWidget::setEnabled); }
        auto* note = new QLabel(Text::tr("Both spindles stand still. The receiving chuck opens, the second spindle moves in and presses, the receiving chuck closes, the other one opens, and the second spindle goes home with its chuck as it is."));
        note->setWordWrap(true);
        g->addRow(note);
        right->addStretch(1);
        QObject::connect(best, &QPushButton::clicked, w, [=] {
            const auto r = transferAt(static_cast<Side>(way->currentIndex()));
            if (!r) { result->setText(coreText(r.error())); return; }
            at.set(std::round(*r * 100) / 100);
            press->setValue(kTransferClearance + 2);
            result->setText(Text::tr("Worked out from typical measures, and %1 mm before the jaws meet the work. Check it on the machine before use.").arg(kTransferClearance));
        });
        return {w, [=] {
            Operation n = op;
            n.comment = comment->text().toStdString(); n.side = static_cast<Side>(way->currentIndex()); n.transferW = at.value();
            n.pressDistance = press->value(); n.pressFeed = feed->value(); n.thrust = thrust->value();
            n.keepHold = hold->isChecked(); n.orient = orient->isChecked(); n.mainAngle = c1->value(); n.secondAngle = c2->value();
            return n;
        }};
    }

    const bool shaped = op.process == Process::Rough || op.process == Process::Contour || op.process == Process::Groove;
    auto* picture = new TurnPicture;
    auto* g1 = group(Text::tr("Process"));
    auto* tool = new QComboBox;
    tool->setObjectName("tool");
    for (int i = 0; i < static_cast<int>(tools.size()); ++i) {
        const Tool& t = tools[static_cast<std::size_t>(i)];
        if (i == op.toolId || toolFits(op.process, t)) tool->addItem(toolIcon(t), QStringLiteral("T%1.%2  %3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)), i);
    }
    tool->setCurrentIndex(std::max(0, tool->findData(op.toolId)));
    explainTools(tool, tools, machine.turns());
    const auto toolNow = [tools, tool] { return tools[static_cast<std::size_t>(std::clamp(tool->currentData().toInt(), 0, static_cast<int>(tools.size()) - 1))]; };
    auto* approach = new QComboBox;
    for (int i = 0; i < 3; ++i) approach->addItem(approachName(static_cast<Approach>(i)));
    approach->setCurrentIndex(static_cast<int>(op.approach));
    g1->addRow(Text::tr("Tool"), tool);
    g1->addRow(Text::tr("Spindle"), side);
    if (shaped) g1->addRow(Text::tr("Approach type"), approach);
    // An inside tool can only work inside, and the other way round.
    QObject::connect(tool, &QComboBox::currentIndexChanged, w, [=] { approach->setCurrentIndex(static_cast<int>(approachFor(toolNow(), op.process, static_cast<Approach>(approach->currentIndex())))); });
    if (op.process == Process::Groove) { // another side needs another grooving tool
        approach->setObjectName("approach");
        auto* missing = new QLabel(Text::tr("There is no grooving tool for this side in the tool list."));
        missing->setObjectName("noTool");
        missing->setWordWrap(true);
        setLook(missing, "warning");
        g1->addRow(missing);
        const auto suits = [=] { const auto a = static_cast<Approach>(approach->currentIndex()); return approachFor(toolNow(), op.process, a) == a; };
        const auto look = [=] {
            const int was = tool->currentIndex();
            if (!suits()) {
                const QSignalBlocker quiet(tool);
                int i = 0;
                for (; i < tool->count(); ++i) { tool->setCurrentIndex(i); if (suits()) break; }
                if (i == tool->count()) tool->setCurrentIndex(was);
            }
            g1->setRowVisible(missing, !suits());
        };
        QObject::connect(approach, &QComboBox::currentIndexChanged, w, look);
        g1->setRowVisible(missing, !suits());
    }
    g1->addRow(Text::tr("Comment"), comment);
    auto* depth = number(op.depthOfCut, 0.01, 100), *stock = number(op.finishStock, 0, 50), *xs = number(op.xStock * 2, 0, 50), *zs = number(op.zStock, 0, 50);
    auto* clr = number(op.clearance, 0.1, 100), *pull = number(op.pullOff, 0, 20), *peck = number(op.peck, 0, 500), *hole = number(op.depth, 0.1, 5000), *cut = takes(number(op.cutOffX * 2, -10, 5000), Takes::Diameter);
    for (const auto& [box, name] : {std::pair{depth, "depthOfCut"}, {stock, "finishStock"}, {xs, "xStock"}, {zs, "zStock"}, {clr, "clearance"}, {pull, "pullOff"}, {cut, "endDiameter"}}) box->setObjectName(name);
    auto* finish = check(Text::tr("Finish pass along the shape"), op.finishPass), *under = check(Text::tr("Rough undercuts"), op.undercuts);
    finish->setObjectName("finishPass");
    tells(depth, op.process == Process::Groove ? Text::tr("The most that is taken in each layer, measured into the groove: in radius, or along Z in the face.")
                                               : Text::tr("The most that is taken in each cut, in radius: 2 mm makes the diameter 4 mm smaller. In facing it is measured along Z. All the cuts are made equal, so they can be a little thinner."));
    tells(pull, Text::tr("How far the insert goes away from the surface after each cut, before it goes back with rapid. The same in X (radius) and Z."));
    tells(stock, Text::tr("What is left on the whole shape after this operation, measured straight out from the surface. An outside diameter becomes twice as much larger. The finish pass of the operation leaves it too."));
    tells(xs, Text::tr("Left only in X, on top of the finish stock. It is measured on the diameter: 0.5 mm makes an outside diameter 0.5 mm larger and a hole 0.5 mm smaller."));
    tells(zs, Text::tr("Left only in Z, on faces and shoulders, on top of the finish stock."));
    tells(clr, op.process == Process::Drill ? Text::tr("How far in front of the stock the drill goes from rapid to feed. Down in a hole it is the same distance before the place where the feed starts.")
             : op.process == Process::CutOff ? Text::tr("How far outside the stock the cut starts, in radius.")
             : op.process == Process::Thread ? Text::tr("How far from the thread the tool goes back for each cut, in radius. An automatic run-in is never shorter than this.")
                                             : Text::tr("How far from the stock the tool goes from rapid to feed, and how far over the stock it moves with rapid. In radius and in Z."));
    tells(peck, op.process == Process::Drill ? Text::tr("How deep each peck goes. 0 drills all of it in one.")
              : op.process == Process::CutOff ? Text::tr("How far in each peck goes, in radius. Between them the insert goes 0.2 mm back to break the chip. 0 cuts all of it in one.")
                                              : Text::tr("How deep each peck goes, measured into the groove. 0 goes to the bottom in one."));
    tells(hole, Text::tr("Measured from the start Z, or from the front of the stock when that is not ticked. A drill is measured to where it has its full diameter, and the point goes deeper. A centre drill is measured to the tip."));
    tells(cut, Text::tr("Where the cut ends. 0 is the centre line, and a number below 0 goes past it."));
    if (op.process == Process::Rough) { g1->addRow(Text::tr("Depth of cut (radius)"), depth); g1->addRow(Text::tr("Pull off"), pull); }
    if (shaped) {
        g1->addRow(Text::tr("Finish stock"), stock);
        auto* extra = new QHBoxLayout;
        extra->addWidget(new QLabel(QStringLiteral("X ⌀")));
        extra->addWidget(xs, 1);
        extra->addWidget(new QLabel(QStringLiteral("Z")));
        extra->addWidget(zs, 1);
        g1->addRow(Text::tr("Extra stock"), extra);
    }
    auto* on = new QComboBox;
    on->setObjectName("noseSide");
    on->addItems({Text::tr("Beside the shape"), Text::tr("Nose centre on the shape"), Text::tr("Inside the shape")});
    on->setCurrentIndex(op.onLine ? 1 : op.within && op.approach == Approach::Face ? 2 : 0);
    on->setToolTip(Text::tr("The large circles at the shape show it, and a click on another circle changes it. On the shape the tool cuts its nose radius past it, and inside the shape twice as much."));
    auto* turn = new QComboBox;
    turn->setObjectName("reverse");
    turn->addItems({Text::tr("From the start of the shape"), Text::tr("From the end of the shape")});
    turn->setCurrentIndex(op.reverse);
    turn->setToolTip(Text::tr("The blue arrow at the shape shows it, and a click on the other arrow changes it. The insert must be able to cut in that direction."));
    if (op.process == Process::Rough || op.process == Process::Contour) g1->addRow(Text::tr("Direction"), turn);
    if (shaped) {
        g1->addRow(Text::tr("Side of the shape"), on);
        const auto offset = [=] {
            const bool face = approach->currentIndex() == static_cast<int>(Approach::Face); // outside and inside have tools of their own
            if (!face && on->currentIndex() == 2) on->setCurrentIndex(0);
            qobject_cast<QStandardItemModel*>(on->model())->item(2)->setEnabled(face);
            for (auto* f : {stock, xs, zs}) f->setDisabled(op.process == Process::Contour && on->currentIndex() == 1);
        };
        QObject::connect(on, &QComboBox::currentIndexChanged, w, offset);
        QObject::connect(approach, &QComboBox::currentIndexChanged, w, offset);
        offset();
    }
    StartRows feedStart;
    if (op.process == Process::Drill) {
        hole->setObjectName("holeDepth");
        auto* mouth = takes(number(0, 0, 1000), Takes::Diameter);
        mouth->setObjectName("mouth");
        mouth->setToolTip(Text::tr("The diameter of the centre hole at the front face. It follows the depth, and the depth follows it."));
        g1->addRow(Text::tr("Depth, full diameter"), hole);
        g1->addRow(Text::tr("Diameter at the front"), mouth);
        auto* tipAt = new QLabel;
        tipAt->setObjectName("tipDepth");
        setLook(tipAt, "dim");
        g1->addRow(QString(), tipAt);
        feedStart = drillStartRows(g1, op);
        // A centre drill is measured to its tip.
        const auto look = [=] {
            const Tool t = toolNow();
            const bool centre = !t.centre.empty();
            g1->setRowVisible(mouth, centre);
            qobject_cast<QLabel*>(g1->labelForField(hole))->setText(centre ? Text::tr("Depth to the tip") : Text::tr("Depth, full diameter"));
            const QSignalBlocker quiet(mouth);
            if (centre) mouth->setValue(t.centreMouth(hole->value()));
            const double point = centre || t.onAxis() == false ? 0 : t.diameter / 2 / std::tan(radians(t.pointAngle / 2));
            g1->setRowVisible(tipAt, point > 0.005);
            tipAt->setText(Text::tr("The point goes %1 deeper, to %2.").arg(lenUnit(point), lenUnit(hole->value() + point)));
            feedStart.show(!centre);
        };
        QObject::connect(hole, &QDoubleSpinBox::valueChanged, w, look);
        QObject::connect(mouth, &QDoubleSpinBox::valueChanged, w, [=](double v) { const QSignalBlocker quiet(hole); hole->setValue(toolNow().centreDepth(v)); });
        QObject::connect(tool, &QComboBox::currentIndexChanged, w, [=] { if (const Tool t = toolNow(); !t.centre.empty()) hole->setValue(t.centreDepth(centreMouthOf(t))); look(); });
        look();
    }
    if (op.process == Process::Drill || op.process == Process::CutOff) g1->addRow(Text::tr("Peck (0 = none)"), peck);
    auto *peckWay = new QComboBox;
    auto *retract = number(op.peckRetract, 0.05, 20);
    peckWay->setObjectName("peckWay"); retract->setObjectName("peckRetract");
    peckWay->addItems({Text::tr("Short retract"), Text::tr("All the way out")});
    peckWay->setCurrentIndex(op.process == Process::Drill ? !op.peckShort : op.peckFull);
    if (op.process == Process::Drill) {
        peck->setObjectName("peck");
        peckWay->setToolTip(Text::tr("All the way out gets rid of the chips in a deep hole. The short retract only breaks the chip, and is faster."));
        tells(retract, Text::tr("How far the drill goes back between two pecks to break the chip."));
        g1->addRow(Text::tr("Between the pecks"), peckWay);
        g1->addRow(Text::tr("Retract"), retract);
        const auto rows = [=] {
            g1->setRowVisible(peckWay, peck->value() > 0);
            g1->setRowVisible(retract, peck->value() > 0 && peckWay->currentIndex() == 0);
        };
        QObject::connect(peck, &QDoubleSpinBox::valueChanged, w, rows);
        QObject::connect(peckWay, &QComboBox::currentIndexChanged, w, rows);
        rows();
    }
    if (op.process == Process::CutOff) g1->addRow(Text::tr("End diameter"), cut);
    g1->addRow(Text::tr("Clearance"), clr);
    // The end of a cut-off, where the part comes loose.
    auto *slow = number(op.slowLast, 0, 500), *slowFeed = number(op.slowFeed, 5, 100, " %", 0), *slowRpm = number(op.slowRpm, 0, 20000, Text::tr(" rpm"), 0), *edge = number(op.edgeBreak, 0, 20);
    if (op.process == Process::CutOff) {
        slow->setObjectName("slowLast"); slowFeed->setObjectName("slowFeed"); slowRpm->setObjectName("slowRpm"); edge->setObjectName("edgeBreak");
        slowRpm->setSpecialValueText(Text::tr("No change"));
        edge->setSpecialValueText(Text::tr("None"));
        tells(slow, Text::tr("How much of the way in is slower at the end, in radius. It counts from where the part comes loose: the end diameter, or the hole when there is one. 4 mm makes it slower from Ø8 in a solid bar."));
        tells(slowFeed, Text::tr("The feed in that part, as a part of the feed under Speed and feed."));
        tells(slowRpm, Text::tr("The spindle turns no faster than this in that part, so that the piece has less speed when it comes loose. It is a constant speed, and it stays until the tool is out again."));
        tells(edge, Text::tr("A chamfer of 45° on the edge at the finished face. The insert cuts a little deeper than the chamfer, goes out, breaks the edge with its corner, and then cuts the part off."));
        auto* box = new QGroupBox(Text::tr("Before the part comes loose"));
        auto* f = new QFormLayout(box);
        left->addWidget(box);
        f->addRow(Text::tr("Slower in the last (radius)"), slow);
        f->addRow(Text::tr("Feed there"), slowFeed);
        f->addRow(Text::tr("Largest spindle speed there"), slowRpm);
        f->addRow(Text::tr("Chamfer on the finished part"), edge);
        const auto some = [=] { for (QWidget* x : std::initializer_list<QWidget*>{slowFeed, slowRpm}) x->setEnabled(slow->value() > 0); };
        QObject::connect(slow, &QDoubleSpinBox::valueChanged, w, some);
        some();
    }
    if (op.process == Process::Rough) { auto* both = new QHBoxLayout; both->addWidget(finish); both->addWidget(under); both->addStretch(1); g1->addRow(both); }
    // A contour in several cuts, and a stop where the part can be measured while there still is something left.
    auto *cuts = integer(op.cuts, 1, 50), *springCuts = integer(op.springCuts, 0, 20);
    auto* apart = number(op.cutStep, 0.01, 20);
    auto* measure = check(Text::tr("Stop to measure before the last cut"), op.measure);
    QGroupBox* several = nullptr;
    if (op.process == Process::Contour) {
        cuts->setObjectName("cuts"); springCuts->setObjectName("springCuts"); apart->setObjectName("cutStep"); measure->setObjectName("measure");
        tells(cuts, Text::tr("How many cuts are made, from the outermost to the finished size. 1 cuts the finished size at once."));
        tells(apart, Text::tr("How much there is between the cuts, straight out from the surface. The last cut takes this much, so 0.1 mm makes an outside diameter 0.2 mm smaller. The operation before must leave more than this, or the cuts before the last one go through the air."));
        tells(springCuts, Text::tr("The last cut is made so many times more, at the same size. It takes what is left because the tool or the part has bent."));
        measure->setToolTip(Text::tr("Do It makes two operations: the cuts before the last one, and the last cut. Between them the tool goes home, and the spindle and the program stop. The program tells which diameters to measure, where the shape is a straight cylinder, and how much the last cut takes. Correct the offset of the tool, and go on."));
        auto* box = several = new QGroupBox(Text::tr("Number of cuts"));
        auto* f = new QFormLayout(box);
        f->addRow(Text::tr("Cuts to the finished size"), cuts);
        f->addRow(Text::tr("Between the cuts"), apart);
        f->addRow(Text::tr("Extra cuts at the finished size"), springCuts);
        f->addRow(measure);
        auto* takesOff = new QLabel;
        takesOff->setObjectName("cutsTake");
        takesOff->setWordWrap(true);
        setLook(takesOff, "dim");
        f->addRow(takesOff);
        const auto rows = [=] {
            cuts->setMinimum(measure->isChecked() ? 2 : 1);
            f->setRowVisible(apart, cuts->value() > 1);
            f->setRowVisible(takesOff, cuts->value() > 1);
            takesOff->setText(Text::tr("The last cut makes the diameter %1 smaller. The operation before has to leave more than %2 on the surface.").arg(lenUnit(2 * apart->value()), lenUnit((cuts->value() - 1) * apart->value())));
            box->setEnabled(on->currentIndex() != 1); // there is only one line to follow
        };
        QObject::connect(cuts, &QSpinBox::valueChanged, w, rows);
        QObject::connect(apart, &QDoubleSpinBox::valueChanged, w, rows);
        QObject::connect(measure, &QCheckBox::toggled, w, rows);
        QObject::connect(on, &QComboBox::currentIndexChanged, w, rows);
        rows();
    }
    // Sharp corners.
    auto* corners = new QComboBox;
    auto* cornerSize = number(op.cornerSize, 0.01, 50);
    corners->addItems({Text::tr("As they are"), Text::tr("Chamfer 45°"), Text::tr("Radius")});
    corners->setCurrentIndex(static_cast<int>(op.corners));
    if (op.process == Process::Rough || op.process == Process::Contour) {
        corners->setObjectName("corners"); cornerSize->setObjectName("cornerSize");
        corners->setToolTip(Text::tr("Breaks the sharp corners that point out of the material, outside, in holes and on faces, between straight lines. Corners less sharp than 110 degrees, such as on a chamfer that is drawn, stay as they are. So do those where the shape goes down again behind them, and the one where the end marker is. The corner at the front is broken also when the start marker is on it."));
        tells(cornerSize, Text::tr("How much the chamfer takes along each side of the corner, or the radius. The chamfer is 45 degrees when the corner is square."));
        g1->addRow(Text::tr("Sharp corners"), corners);
        g1->addRow(Text::tr("Size"), cornerSize);
    }
    // Long chips.
    auto* chips = check(Text::tr("Break the chips"), op.chipBreak);
    auto *chipLength = number(op.chipLength, 0.1, 200, " m", 1), *chipBack = number(op.chipRetract, 0.1, 10);
    auto* everyMm = new QLabel;
    const bool canBreak = op.process == Process::Rough || op.process == Process::Contour;
    if (canBreak) {
        chips->setObjectName("chipBreak"); chipLength->setObjectName("chipLength"); chipBack->setObjectName("chipRetract"); everyMm->setObjectName("chipEvery");
        setLook(everyMm, "dim");
        everyMm->setWordWrap(true);
        chips->setToolTip(op.process == Process::Contour ? Text::tr("The insert lets go of the work so often that the chips stay short. It can leave a mark in the surface for each time.") : Text::tr("The insert lets go of the work so often that the chips stay short. Use it for materials that make long chips, such as stainless steel and aluminium."));
        tells(chipLength, Text::tr("No chip gets much longer than this. How far the tool goes before it lets go follows from the feed and the diameter."));
        tells(chipBack, Text::tr("How far the insert goes back and out before it cuts on. The same in X (radius) and Z."));
        g1->addRow(chips);
        g1->addRow(Text::tr("Longest chip"), chipLength);
        g1->addRow(Text::tr("Retract that breaks it"), chipBack);
        g1->addRow(everyMm);
    }

    auto *grooveRough = new QComboBox, *grooveFinish = new QComboBox, *begin = new QComboBox;
    auto *step = number(op.stepover, 0, 100), *left_ = number(op.grooveStock, 0, 10), *firstFeed = number(op.firstFeed, 5, 200, " %", 0);
    auto *zigzag = check(Text::tr("Cut both ways"), op.zigzag), *peckFirst = check(Text::tr("Only for cuts into solid material"), op.peckFirst);
    auto* roll = takes(number(op.rollRadius, 0, 100), Takes::Radius);
    auto* thin = check(Text::tr("Faster feed for thin chips"), op.thinChips);
    if (op.process == Process::Groove) {
        tells(step, Text::tr("How far the insert moves sideways from one plunge to the next. From the insert: 80 % of its width, less when the corners have a large radius, and less in a narrow groove."));
        tells(left_, Text::tr("What the roughing leaves on the walls and the bottom for the finish pass, straight out from the surface. It is left also when the finish pass is an operation of its own."));
        tells(retract, Text::tr("How far the insert goes back between two pecks to break the chip."));
        tells(firstFeed, Text::tr("The feed for the plunges into solid material, as a part of the feed under Speed and feed. In the dynamic strategy it is the feed on the arcs into the cut."));
        roll->setObjectName("rollRadius"); thin->setObjectName("thinChips"); firstFeed->setObjectName("firstFeed");
        roll->setSpecialValueText(Text::tr("From the insert"));
        roll->setToolTip(Text::tr("The layers roll down from one wall and up at the other on an arc with this radius, without touching the walls. The corners are cut afterwards, with smaller and smaller arcs. From the insert: 1.25 times its width. It is made smaller where the groove is narrow."));
        thin->setToolTip(Text::tr("The feed is then the thickness of the chip. A round edge makes a thinner chip in a thin cut, so the tool is fed faster, up to three times. It follows how much of the edge cuts, also on the arcs and in the corners."));
        grooveRough->setObjectName("grooveRough"); grooveFinish->setObjectName("grooveFinish"); begin->setObjectName("grooveStart"); step->setObjectName("stepover"); peck->setObjectName("peck"); depth->setObjectName("layer"); left_->setObjectName("grooveStock");
        grooveRough->addItems({Text::tr("Plunge from one side"), Text::tr("Plunge from the middle"), Text::tr("Every other plunge, then the ribs"), Text::tr("Plunge layer by layer"), Text::tr("Plunge and turn sideways"), Text::tr("None, only finish"), Text::tr("Dynamic: open the middle, corners last")});
        grooveRough->setCurrentIndex(static_cast<int>(op.grooveRough));
        grooveFinish->addItems({Text::tr("From both walls to the middle"), Text::tr("All in one cut"), Text::tr("One corner first, then the rest"), Text::tr("None")});
        grooveFinish->setCurrentIndex(op.finishPass || op.grooveRough == GrooveRough::None ? static_cast<int>(op.grooveFinish) : 3);
        begin->addItems({QString(), QString()});
        begin->setCurrentIndex(op.grooveReverse);
        step->setSpecialValueText(Text::tr("From the insert"));
        peck->setSpecialValueText(Text::tr("None"));
        g1->addRow(Text::tr("Start at"), begin);
        auto* f1 = new QFormLayout, *f2 = new QFormLayout;
        auto *b1 = new QGroupBox(Text::tr("Roughing")), *b2 = new QGroupBox(Text::tr("Finishing"));
        b1->setLayout(f1); b2->setLayout(f2);
        left->addWidget(b1); left->addWidget(b2);
        f1->addRow(Text::tr("Strategy"), grooveRough);
        f1->addRow(Text::tr("Between the plunges"), step);
        f1->addRow(Text::tr("Depth of each layer"), depth);
        f1->addRow(zigzag);
        f1->addRow(Text::tr("Radius into and out of the cut"), roll);
        f1->addRow(thin);
        f1->addRow(Text::tr("Peck"), peck);
        f1->addRow(Text::tr("Between the pecks"), peckWay);
        f1->addRow(Text::tr("Retract"), retract);
        f1->addRow(peckFirst);
        f1->addRow(Text::tr("Feed into solid material"), firstFeed);
        f2->addRow(Text::tr("Way"), grooveFinish);
        f2->addRow(Text::tr("Left for the finish pass"), left_);
        const auto rows = [=] {
            const auto r = static_cast<GrooveRough>(grooveRough->currentIndex());
            const bool some = r != GrooveRough::None, rolls = r == GrooveRough::Dynamic, layers = r == GrooveRough::Layers || r == GrooveRough::Turn || rolls, pecks = some && !layers;
            f1->setRowVisible(roll, rolls);
            f1->setRowVisible(thin, rolls);
            qobject_cast<QLabel*>(f1->labelForField(firstFeed))->setText(rolls ? Text::tr("Feed on the arc into the cut") : Text::tr("Feed into solid material"));
            f1->setRowVisible(step, some && r != GrooveRough::Turn && !rolls);
            f1->setRowVisible(depth, layers);
            f1->setRowVisible(zigzag, layers);
            f1->setRowVisible(peck, pecks);
            for (QWidget* x : std::initializer_list<QWidget*>{peckWay, peckFirst}) f1->setRowVisible(x, pecks && peck->value() > 0);
            f1->setRowVisible(retract, pecks && peck->value() > 0 && peckWay->currentIndex() == 0);
            f1->setRowVisible(firstFeed, some);
            f2->setRowVisible(left_, some); // also when another operation does the finishing
            const bool face = approach->currentIndex() == static_cast<int>(Approach::Face);
            begin->setItemText(0, face ? Text::tr("The largest diameter") : Text::tr("The front"));
            begin->setItemText(1, face ? Text::tr("The smallest diameter") : Text::tr("The chuck side"));
        };
        QObject::connect(grooveRough, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(grooveRough, &QComboBox::activated, w, [=](int i) { // the layers have to be thin
            if (const Tool t = toolNow(); i == static_cast<int>(GrooveRough::Dynamic) && depth->value() > 0.25 * t.width) depth->setValue(grooveLayer(GrooveRough::Dynamic, t.width));
        });
        QObject::connect(grooveFinish, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(peckWay, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(approach, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(peck, &QDoubleSpinBox::valueChanged, w, rows);
        rows();
    }

    // How roughing takes the stock away, and when it stops for a new insert.
    auto *style = new QComboBox, *newInsert = new QComboBox;
    auto *bothWays = check(Text::tr("Cut both ways"), op.bothWays), *slopes = check(Text::tr("Slope every other layer"), op.rampLayers), *roundFeed = check(Text::tr("Faster feed for thin chips"), op.roundFeed);
    auto *insertLength = number(op.insertLength, 1, 100000, " m", 0), *insertTime = number(op.insertTime, 0.1, 1000, " min", 1);
    if (op.process == Process::Rough) {
        style->setObjectName("roughStyle"); newInsert->setObjectName("insertChange"); bothWays->setObjectName("bothWays"); slopes->setObjectName("rampLayers"); roundFeed->setObjectName("roundFeed");
        insertLength->setObjectName("insertLength"); insertTime->setObjectName("insertTime"); roll->setObjectName("rollRadius"); thin->setObjectName("thinChips"); firstFeed->setObjectName("firstFeed");
        style->addItems({Text::tr("Level layers"), Text::tr("Dynamic, for round inserts"), Text::tr("Follows the shape")});
        style->setCurrentIndex(static_cast<int>(op.roughStyle));
        style->setToolTip(Text::tr("Level layers go straight along the work. Dynamic takes thin layers that roll in and out of the work on arcs, so that a round insert never meets a shoulder with all of its edge. Follows the shape is for castings and forgings that have the shape already: every layer lies a little further out than the one after it."));
        newInsert->addItems({Text::tr("No stop"), Text::tr("After a length of cut"), Text::tr("After a time in the cut")});
        newInsert->setCurrentIndex(static_cast<int>(op.insertChange));
        newInsert->setToolTip(Text::tr("The tool goes free and home, the program stops with M0, and the cut goes on from the same place. A level layer that is too long is divided there."));
        bothWays->setToolTip(Text::tr("Every other cut goes back towards the start, so there are fewer moves in the air. The insert must be able to cut both ways, as a round or a neutral one."));
        slopes->setToolTip(Text::tr("Every other layer goes from half the depth to all of it, and the next one is level. The place on the edge where the surface of the work meets it then moves all the time, and the insert does not get a notch there. It gives more cuts."));
        roundFeed->setToolTip(Text::tr("A round insert makes a thinner chip in a shallow cut. The feed is then the thickness of the chip, and the tool is fed up to three times faster. The last bit before a shoulder goes with the ordinary feed."));
        roll->setSpecialValueText(Text::tr("From the insert"));
        roll->setToolTip(Text::tr("The layers roll into the work and out of it on an arc with this radius. From the insert: 1.25 times its diameter. It is made smaller where there is little room."));
        thin->setToolTip(Text::tr("The feed is then the thickness of the chip. A round edge makes a thinner chip in a thin cut, so the tool is fed faster, up to three times. It follows how much of the edge cuts, also on the arcs and in the corners."));
        tells(firstFeed, Text::tr("The feed on the arcs into the cut, as a part of the feed under Speed and feed."));
        tells(insertLength, Text::tr("How many metres of work one edge cuts before it is changed, measured around the work."));
        tells(insertTime, Text::tr("How many minutes one edge is in the cut before it is changed."));
        auto* fast = new QLabel;
        fast->setObjectName("roundFeedText"); fast->setWordWrap(true);
        setLook(fast, "dim");
        auto* box = new QGroupBox(Text::tr("Strategy"));
        auto* f = new QFormLayout(box);
        left->addWidget(box);
        f->addRow(Text::tr("Way of cutting"), style);
        f->addRow(Text::tr("Radius into and out of the cut"), roll);
        f->addRow(Text::tr("Feed on the arc into the cut"), firstFeed);
        f->addRow(thin);
        auto* ways = new QHBoxLayout;
        ways->addWidget(bothWays); ways->addWidget(slopes); ways->addStretch(1);
        f->addRow(ways);
        f->addRow(roundFeed);
        f->addRow(fast);
        f->addRow(Text::tr("Stop for a new insert"), newInsert);
        f->addRow(Text::tr("Length for each edge"), insertLength);
        f->addRow(Text::tr("Time for each edge"), insertTime);
        const auto rows = [=] {
            const Tool t = toolNow();
            const auto s = static_cast<RoughStyle>(style->currentIndex());
            const bool rolls = s == RoughStyle::Dynamic, ball = t.insert == "R" && !rolls;
            box->setVisible(!t.groove());
            for (QWidget* x : std::initializer_list<QWidget*>{roll, firstFeed, thin}) f->setRowVisible(x, rolls);
            slopes->setVisible(s == RoughStyle::Layers);
            f->setRowVisible(roundFeed, ball);
            f->setRowVisible(fast, ball && s == RoughStyle::Layers);
            const double x = std::clamp(depth->value() / std::max(t.noseRadius, 0.01), 0.01, 1.0);
            fast->setText(Text::tr("The chip is %1 % of the feed at the full depth of cut, which is %2 % of the insert diameter.").arg(100 * std::sqrt(2 * x - x * x), 0, 'f', 0).arg(50 * depth->value() / std::max(t.noseRadius, 0.01), 0, 'f', 0));
            f->setRowVisible(insertLength, newInsert->currentIndex() == 1);
            f->setRowVisible(insertTime, newInsert->currentIndex() == 2);
        };
        for (QComboBox* b : {style, newInsert, tool}) QObject::connect(b, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(depth, &QDoubleSpinBox::valueChanged, w, rows);
        QObject::connect(style, &QComboBox::activated, w, [=](int i) { // the layers have to be thin
            if (const Tool t = toolNow(); i == static_cast<int>(RoughStyle::Dynamic) && depth->value() > 0.3 * t.noseRadius + 1e-9) depth->setValue(std::max(0.1, std::round(2 * t.noseRadius) / 10));
        });
        rows();
    }

    auto* major = takes(number(op.threadDiameter, 0.1), Takes::Diameter), *pitch = number(op.pitch, 0.05, 100, " mm", 4), *tdepth = number(op.threadDepth, 0.01, 50), *first = number(op.firstCut, 0.01, 20), *allow = number(op.threadAllowance, 0, 5);
    auto* spring = integer(op.springPasses, 1, 20);
    auto* cycle = check(Text::tr("Use the thread cycle of the machine"), op.threadCycle);
    auto* form = new QComboBox, *standard = new QComboBox, *infeed = new QComboBox;
    auto* tpi = number(25.4 / op.pitch, 0.25, 200, Text::tr(" per inch"));
    tpi->setKeyboardTracking(false); // it writes back what the pitch makes of it
    auto* starts = integer(op.threadStarts, 1, 12);
    auto* runOut = number(op.threadRunOut, 0, 9.9, Text::tr(" × lead"), 1);
    auto* fromShape = check(Text::tr("Diameter from the selected shape"), op.threadFromShape);
    auto *runIn = number(op.threadRunIn, 0, 200), *least = number(op.smallestCut, 0, 5), *steeper = number(op.flankFree, 0, 5, "°", 1);
    auto* rpm = number(op.rpm, 1, 20000, Text::tr(" rpm"), 0);
    auto* passes = new QLabel;
    passes->setWordWrap(true);
    const auto reading = std::make_shared<std::optional<double>>(); // the diameter of the selected shape
    std::function<void(const std::optional<double>&)> found = [](const std::optional<double>&) {}; // it is known
    auto* foundText = new QLabel(w);
    foundText->setVisible(op.process == Process::Thread);
    first->setObjectName("firstCut"); allow->setObjectName("threadAllowance"); runOut->setObjectName("runOut");
    if (op.process == Process::Thread) {
        auto* box = new QGroupBox(Text::tr("Thread")); // on the left, or the window becomes too tall
        auto* t = new QFormLayout(box);
        left->addWidget(box);
        form->setObjectName("form"); fromShape->setObjectName("threadFromShape"); standard->setObjectName("standard"); major->setObjectName("threadDiameter"); pitch->setObjectName("pitch"); tdepth->setObjectName("threadDepth");
        for (int i = 0; i < kThreadForms; ++i) form->addItem(threadIcon(static_cast<ThreadForm>(i)), coreText(threadShape(static_cast<ThreadForm>(i)).name));
        form->setIconSize({44, 26});
        form->setCurrentIndex(static_cast<int>(op.threadForm));
        infeed->addItems({Text::tr("Along the flank"), Text::tr("Straight in")});
        infeed->setCurrentIndex(op.flankInfeed ? 0 : 1);
        standard->setMaxVisibleItems(24);
        tells(major, Text::tr("Outside: the major diameter of the thread. Inside: the diameter of the hole before the thread is cut."));
        tells(pitch, Text::tr("From one thread to the next. With several starts, the tool moves the pitch times the number of starts for each turn."));
        tells(tpi, Text::tr("The pitch in another way: how many threads there are in one inch. The two follow each other."));
        tells(starts, Text::tr("How many threads run beside each other. 1 is an ordinary thread."));
        tells(tdepth, Text::tr("From the crest to the bottom of the thread, in radius. Calculate finds it from the thread form, the pitch and the nose radius of the insert."));
        tells(first, Text::tr("How deep the first cut goes, in radius. The cuts after it are thinner and thinner, so that each of them takes about as much material."));
        tells(allow, Text::tr("What is left for the last cut, in radius. 0 makes no cut of its own for it."));
        tells(spring, Text::tr("How many cuts are made at the full depth. More than 1 takes what is left because the tool or the part has bent."));
        tells(runOut, Text::tr("How long before the end the tool starts to go out of the thread at 45°, in leads. 0 goes straight out at the end, and needs a groove there."));
        t->addRow(Text::tr("Thread form"), form);
        t->addRow(Text::tr("Standard thread"), standard);
        t->addRow(Text::tr("Diameter (outside: major, inside: hole)"), major);
        t->addRow(fromShape);
        foundText->setObjectName("threadFound");
        foundText->setWordWrap(true);
        t->addRow(foundText);
        t->addRow(Text::tr("Pitch"), pitch);
        t->addRow(Text::tr("Threads per inch"), tpi);
        t->addRow(Text::tr("Number of starts"), starts);
        auto* best = new QToolButton;
        best->setText(Text::tr("Calculate"));
        best->setToolTip(Text::tr("The depth for this thread and the nose radius of the chosen insert"));
        t->addRow(Text::tr("Thread depth (radius)"), rowWidget({best, tdepth}));
        t->addRow(Text::tr("First cut (radius)"), first);
        t->addRow(Text::tr("Finishing allowance (radius)"), allow);
        t->addRow(Text::tr("Finishing passes"), spring);
        t->addRow(Text::tr("Infeed"), infeed);
        runIn->setObjectName("runIn"); least->setObjectName("smallestCut"); steeper->setObjectName("flankFree"); passes->setObjectName("passes"); cycle->setObjectName("threadCycle");
        runIn->setSpecialValueText(Text::tr("Automatic"));
        least->setSpecialValueText(Text::tr("None"));
        tells(runIn, Text::tr("How far in front of the thread the tool starts, so that the axis is up to speed when the insert meets the work. Automatic: the clearance, and at least two leads."));
        const QString own = Text::tr("The thread cycle of the machine decides this itself. Untick the cycle to use it.");
        const QString leastText = Text::tr("No cut before the finishing is thinner than this, in radius. A cut that is too thin rubs, and the insert wears. The finishing cut is as thick as the finishing allowance."), steeperText = Text::tr("How much steeper than the flank the insert goes in. With 0 it follows the flank exactly and the back edge rubs. 0.5 to 1° lets it cut a little.");
        t->addRow(Text::tr("Steeper than the flank"), steeper);
        t->addRow(Text::tr("Smallest cut (radius)"), least);
        t->addRow(Text::tr("Run-in"), runIn);
        t->addRow(Text::tr("Run-out"), runOut);
        t->addRow(cycle);
        const auto byHand = [=] {
            const bool mine = !cycle->isChecked();
            least->setEnabled(mine);
            steeper->setEnabled(mine && infeed->currentIndex() == 0);
            tells(least, mine ? leastText : leastText + "\n\n" + own);
            tells(steeper, mine ? steeperText : steeperText + "\n\n" + own);
        };
        QObject::connect(cycle, &QCheckBox::toggled, w, byHand);
        QObject::connect(infeed, &QComboBox::currentIndexChanged, w, byHand);
        byHand();
        t->addRow(passes);
        const auto formNow = [=] { return static_cast<ThreadForm>(form->currentIndex()); };
        const auto count = [=] {
            Operation n = op;
            n.firstCut = first->value(); n.threadDepth = tdepth->value(); n.threadAllowance = allow->value(); n.springPasses = spring->value(); n.smallestCut = least->value(); n.threadCycle = cycle->isChecked();
            n.pitch = pitch->value(); n.threadStarts = starts->value(); n.clearance = clr->value(); n.threadRunIn = runIn->value();
            const double speed = n.pitch * n.threadStarts * rpm->value() / (inches() ? 25.4 : 1);
            const std::vector<double> all = threadCuts(n);
            QStringList each;
            for (std::size_t i = 0; i < all.size(); ++i) if (const double d = all[i] - (i ? all[i - 1] : 0); all.size() < 9 || i < 4 || i + 3 > all.size()) each << len(d); else if (i == 4) each << QStringLiteral("…");
            passes->setText(Text::tr("%1 passes").arg(static_cast<int>(all.size()) * starts->value()) + (n.threadCycle ? QString() : ": " + each.join(", ")) + ". " + Text::tr("Run-in %1, feed %2.").arg(lenUnit(threadRunIn(n)), num(speed, inches() ? 1 : 0) + (inches() ? " in/min" : " mm/min")));
        };
        const auto core = [=] {
            const bool in = toolNow().inside(), follows = fromShape->isChecked();
            const double d = follows ? reading->value_or(0) : major->value();
            QString text;
            bool odd = false;
            if (follows && d <= 0) text = Text::tr("The diameter is read from the shape when it is selected.");
            else {
                if (follows) {
                    const auto& all = threadSizes();
                    const auto same = std::ranges::find_if(all, [&](const ThreadSize& z) { return z.form == static_cast<ThreadForm>(form->currentIndex()) && std::abs(z.pitch - pitch->value()) < 0.002 && std::abs(threadDiameterOf(z, in) - d) < 0.06; });
                    odd = same == all.end();
                    text = Text::tr("The shape is ⌀%1: ").arg(len(d)) + (odd ? Text::tr("no standard thread with this pitch.") : QString::fromStdString(same->name) + ".") + " ";
                }
                text += in ? Text::tr("⌀%1 at the bottom of the thread.").arg(len(d + 2 * tdepth->value())) : Text::tr("Core ⌀%1.").arg(len(d - 2 * tdepth->value()));
            }
            setLook(foundText, odd ? "warning" : "dim");
            foundText->setText(text);
        };
        found = [=](const std::optional<double>& d) { *reading = d; core(); };
        for (auto* f : {major, pitch, tdepth}) QObject::connect(f, &QDoubleSpinBox::valueChanged, w, core);
        for (auto* f : {form, tool}) QObject::connect(f, &QComboBox::currentIndexChanged, w, core);
        QObject::connect(fromShape, &QCheckBox::toggled, w, core);
        const auto fill = [=] { // the standard threads of this form
            const QSignalBlocker quiet(standard);
            const bool in = toolNow().inside();
            standard->clear();
            standard->addItem(Text::tr("Own measures"), -1);
            const auto& all = threadSizes();
            for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                const ThreadSize& z = all[static_cast<std::size_t>(i)];
                if (z.form != formNow() && !(formNow() == ThreadForm::MetricJ && z.form == ThreadForm::Metric)) continue;
                standard->addItem(QString::fromStdString(z.name), i);
                if (std::abs(z.pitch - pitch->value()) < 0.002 && std::abs(threadDiameterOf(z, in) - major->value()) < 0.002) standard->setCurrentIndex(standard->count() - 1);
            }
        };
        const auto calculate = [=] {
            const double d = std::round(threadDepthFor(formNow(), pitch->value(), toolNow().inside(), toolNow()) * 1000) / 1000;
            tdepth->setValue(d);
            first->setValue(std::round(firstCutFor(pitch->value(), d, allow->value()) * 100) / 100);
            count();
        };
        QObject::connect(best, &QToolButton::clicked, w, calculate);
        QObject::connect(form, &QComboBox::activated, w, [=] { fill(); calculate(); });
        QObject::connect(standard, &QComboBox::activated, w, [=](int i) {
            const int k = standard->itemData(i).toInt();
            if (k < 0) return;
            const ThreadSize& z = threadSizes()[static_cast<std::size_t>(k)];
            major->setValue(threadDiameterOf(z, toolNow().inside()));
            fromShape->setChecked(false);
            pitch->setValue(z.pitch);
            calculate();
            const QSignalBlocker quiet(standard);
            standard->setCurrentIndex(i);
        });
        QObject::connect(tool, &QComboBox::currentIndexChanged, w, [=] { // the same thread with another insert
            const int k = standard->currentData().toInt();
            if (k >= 0) major->setValue(threadDiameterOf(threadSizes()[static_cast<std::size_t>(k)], toolNow().inside()));
            const Tool n = toolNow();
            if (n.fullProfile) { form->setCurrentIndex(static_cast<int>(n.threadForm)); pitch->setValue(n.pitchMax); }
            fill();
            calculate();
        });
        QObject::connect(pitch, &QDoubleSpinBox::valueChanged, w, [=](double p) { { const QSignalBlocker quiet(tpi); tpi->setValue(25.4 / p); } fill(); calculate(); });
        QObject::connect(tpi, &QDoubleSpinBox::valueChanged, w, [=](double n) { pitch->setValue(25.4 / n); });
        QObject::connect(major, &QDoubleSpinBox::valueChanged, w, fill);
        QObject::connect(fromShape, &QCheckBox::toggled, major, &QWidget::setDisabled);
        major->setDisabled(op.threadFromShape);
        for (auto* f : {tdepth, first, allow, least, runIn, clr, rpm}) QObject::connect(f, &QDoubleSpinBox::valueChanged, w, count);
        QObject::connect(cycle, &QCheckBox::toggled, w, count);
        for (auto* f : {spring, starts}) QObject::connect(f, &QSpinBox::valueChanged, w, count);
        fill();
        count();
    }

    const WayBox ways = choosesWay(op.process) ? wayBox(op, mill.ways) : WayBox{};
    if (ways.box) {
        left->addWidget(ways.box);
        const auto rows = [=] { ways.finishing(op.process == Process::Rough ? finish->isChecked() : op.process != Process::Groove || grooveFinish->currentIndex() < 3); };
        QObject::connect(finish, &QCheckBox::toggled, w, rows);
        QObject::connect(grooveFinish, &QComboBox::currentIndexChanged, w, rows);
        rows();
    }

    auto* g2 = group(Text::tr("Machining markers"));
    const Limit z0(op.limits.zStart, 1), z1(op.limits.zEnd, 1), x0(op.limits.xMin, 2), x1(op.limits.xMax, 2);
    for (const Limit* l : {&z0, &z1}) takes(l->box, Takes::Z);
    for (const Limit* l : {&x0, &x1}) takes(l->box, Takes::Diameter);
    tells(z0.box, op.process == Process::Drill ? Text::tr("Where the depth of the hole is measured from. Unticked, it is the front of the stock.")
                : op.process == Process::Thread ? Text::tr("Where the thread starts. The tool starts further out.") : op.process == Process::Groove ? Text::tr("The cut starts here, and what lies in front of this Z is left alone. Unticked, it follows the markers.")
                : Text::tr("The cut starts here. The insert comes in from the front, and stock that stands in the way in front of this Z is cut at the feed. Unticked, it follows the markers."));
    tells(z1.box, op.process == Process::CutOff ? Text::tr("The back face of the part. The insert cuts behind it, so its width comes off the rest of the bar.")
                : op.process == Process::Thread ? Text::tr("Where the thread ends.") : Text::tr("The cut ends here, and what lies closer to the chuck is left alone. Unticked, it follows the markers."));
    const auto about = [=, blade = op.process == Process::Groove] { // where the first cut is, and where the last one ends
        const auto way = static_cast<Approach>(approach->currentIndex());
        const QString from = Text::tr("The cuts start at this diameter. Stock on the other side of it has to be gone already, or the first cut takes all of it. Unticked, it follows the markers.");
        const QString last = blade ? Text::tr("The cuts end at this diameter. Unticked, it follows the markers.") : Text::tr("The cuts end at this diameter. It is for the centre of the nose, so the insert can cut up to its nose radius past it. Unticked, it follows the markers.");
        tells(x0.box, way == Approach::Inside ? from : last);
        tells(x1.box, way == Approach::Inside ? last : from);
    };
    QObject::connect(approach, &QComboBox::currentIndexChanged, w, about);
    about();
    if (op.process != Process::CutOff) g2->addRow(Text::tr("Start Z"), z0.widget());
    if (op.process != Process::Drill) g2->addRow(op.process == Process::CutOff ? Text::tr("Finished face Z") : Text::tr("End Z"), z1.widget());
    if (shaped) { g2->addRow(Text::tr("Smallest diameter"), x0.widget()); g2->addRow(Text::tr("Largest diameter"), x1.widget()); }
    auto* fromModel = new QPushButton(Text::tr("Use the selection in the model"));
    fromModel->setObjectName("fromModel");
    g2->addRow(fromModel);
    auto* hint = new QLabel((op.process == Process::Drill ? Text::tr("Unticked, the depth is measured from the front of the stock as it is then.") : op.process == Process::CutOff ? Text::tr("The cut-off needs this Z, so tick it. The insert cuts behind it.") : Text::tr("Unticked limits follow the markers on the selected shape."))
                            + " " + Text::tr("On the second spindle, Z0 is the finished back face."));
    hint->setWordWrap(true);
    hint->setObjectName("limitHint");
    for (const auto& [l, name] : {std::pair{&z0, "zStart"}, {&z1, "zEnd"}, {&x0, "xMin"}, {&x1, "xMax"}}) { l->box->setObjectName(name); l->on->setObjectName(QByteArray(name) + "On"); }
    g2->addRow(hint);
    QObject::connect(fromModel, &QPushButton::clicked, w, [=] {
        const auto b = pick(static_cast<Side>(side->currentIndex()));
        if (!b) { hint->setText(Text::tr("Select faces, edges or geometry in the model first.")); return; }
        if (op.process == Process::Groove && (approach->currentIndex() == static_cast<int>(Approach::Face) ? b->xMax - b->xMin : b->zMax - b->zMin) < toolNow().width - 1e-6) {
            hint->setText(Text::tr("The selection is narrower than the insert. Leave the limits unticked, and the markers are followed."));
            return;
        }
        z0.set(b->zMax);
        z1.set(b->zMin);
        if (op.process == Process::Drill && b->zMax - b->zMin > 0.1) hole->setValue(b->zMax - b->zMin);
        if (shaped && b->xMax - b->xMin > 1e-6) { x0.set(b->xMin); x1.set(b->xMax); }
    });

    auto* g3 = group(Text::tr("Speed and feed"));
    auto* css = check(Text::tr("Constant surface speed (G96)"), op.css);
    auto* speed = number(op.cuttingSpeed, 1, 3000, " m/min", 0), *maxRpm = number(op.maxRpm, 1, 20000, Text::tr(" rpm"), 0), *feed = number(op.feed, 0.001, 50, Text::tr(" mm/rev"));
    tells(speed, Text::tr("The speed where the insert cuts. The spindle turns faster when the diameter gets smaller, up to the largest spindle speed."));
    tells(maxRpm, Text::tr("The spindle never turns faster than this, also near the centre line. It is written in the program."));
    tells(rpm, Text::tr("The spindle turns with this speed all the time, whatever the diameter is."));
    tells(feed, Text::tr("How far the tool goes for each turn of the spindle."));
    if (op.process == Process::Thread || op.process == Process::Drill) css->setChecked(false);
    if (op.process != Process::Thread && op.process != Process::Drill) g3->addRow(css);
    g3->addRow(Text::tr("Cutting speed"), speed);
    g3->addRow(Text::tr("Largest spindle speed"), maxRpm);
    auto* there = number(0, 0, 5000, " m/min", 1); // worked out from the spindle speed, which is what is kept
    there->setObjectName("speedThere");
    there->setKeyboardTracking(false); // it writes back what a whole spindle speed makes of it
    tells(there, op.process == Process::Thread ? Text::tr("The cutting speed at the diameter of the thread. It follows the spindle speed, and the spindle speed follows it.") : Text::tr("The cutting speed at the full diameter of the drill. It follows the spindle speed, and the spindle speed follows it."));
    g3->addRow(Text::tr("Cutting speed"), there);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    auto* reached = new QLabel; // where the largest speed takes over
    reached->setObjectName("speedReached");
    reached->setWordWrap(true);
    g3->addRow(reached);
    auto* limit = new QLabel;
    limit->setObjectName("rpmLimit");
    limit->setWordWrap(true);
    g3->addRow(limit);
    maxRpm->setObjectName("maxRpm");
    rpm->setObjectName("rpm");
    css->setObjectName("css");
    speed->setObjectName("speed");
    feed->setObjectName("feed");
    const auto limitNow = [=] { return limits ? limits(side->currentIndex() == 1 ? Side::Sub : Side::Main) : RpmLimit{}; };
    // The field shows whole numbers; the speed behind it is kept until another one is put in.
    const auto speedNow = [=, kept = op.cuttingSpeed, shown = speed->value()] { return speed->value() == shown ? kept : speed->value(); };
    // A speed that nobody has typed follows the diameter of the thread, as in Do It.
    if (op.process == Process::Thread) QObject::connect(major, &QDoubleSpinBox::valueChanged, w, [=, was = op.threadDiameter](double now) mutable {
        const double before = limitNow().held(clearRpm(speedNow(), was));
        was = now;
        if (std::abs(rpm->value() - before) < 0.5) rpm->setValue(limitNow().held(clearRpm(speedNow(), now)));
    });
    const auto showLimit = [=] {
        const RpmLimit now = limitNow();
        limit->setText(limitText(now));
        setLook(limit, now.by == RpmLimit::By::Nothing ? "warning" : now.over((css->isChecked() ? maxRpm : rpm)->value()) ? "problem" : "dim");
    };
    const auto across = [=] { const Tool t = toolNow(); return op.process == Process::Thread ? major->value() : op.process != Process::Drill ? 0.0 : t.centre.empty() ? t.diameter : centreMouthOf(t); };
    // With the diameter from the shape, Do It works the spindle speed out again for a speed that stands as it was given. The diameter
    // in the field does not count then.
    const auto fromIt = [=] { return op.process == Process::Thread && fromShape->isChecked(); };
    const auto given = [=] { return std::abs(rpm->value() - limitNow().held(clearRpm(speedNow(), major->value()))) < 0.5; };
    // The process with the choices that decide which part of the selected shape it is about.
    const auto shapeHere = [=] {
        Operation n = op;
        n.approach = shaped ? static_cast<Approach>(approach->currentIndex()) : op.process == Process::Thread && toolNow().inside() ? Approach::Inside : op.approach;
        n.toolId = tool->currentData().toInt();
        n.side = static_cast<Side>(side->currentIndex());
        return shapeNow ? shapeNow(n) : std::nullopt;
    };
    const auto showSpeed = [=] {
        const double d = fromIt() ? reading->value_or(0) : across();
        double v = rpm->value() * std::numbers::pi * d / 1000;
        if (fromIt() && given()) {
            const double free = clearRpm(speedNow(), d > 0 ? d : major->value()), held = limitNow().held(free);
            v = d > 0 && held < free ? held * std::numbers::pi * d / 1000 : speedNow();
        }
        g3->setRowVisible(there, v > 0);
        { const QSignalBlocker quiet(there); there->setValue(v); }
        g3->setRowVisible(reached, css->isChecked());
        if (!css->isChecked()) return;
        const double from = speedNow() * 1000 / (std::numbers::pi * std::max(1.0, maxRpm->value()));
        const auto shape = shapeHere();
        const double widest = std::min(x1.value().value_or(1e9), shape ? shape->widest : 0) * 2;
        const bool never = widest > 0 && widest < from - 0.05; // the cutting speed is not reached anywhere
        setLook(reached, never ? "warning" : "dim");
        reached->setText(Text::tr("Largest speed from ⌀%1 and inwards.").arg(len(std::round(from * 10) / 10)) + (never ? " " + Text::tr("The cut is at most ⌀%1, so it only gets %2.").arg(len(widest), speedText(std::round(widest * std::numbers::pi * maxRpm->value() / 1000))) : QString()));
    };
    QObject::connect(there, &QDoubleSpinBox::valueChanged, w, [=](double v) {
        if (fromIt()) { speed->setValue(v); rpm->setValue(limitNow().held(clearRpm(speedNow(), major->value()))); showSpeed(); }
        else if (const double d = across(); d > 0) rpm->setValue(std::round(v * 1000 / (std::numbers::pi * d)));
    });
    QObject::connect(fromShape, &QCheckBox::toggled, w, showSpeed);
    for (QDoubleSpinBox* b : {speed, maxRpm, rpm, major, hole, x1.box}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, showSpeed);
    QObject::connect(tool, &QComboBox::currentIndexChanged, w, showSpeed);
    for (QDoubleSpinBox* b : {maxRpm, rpm}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, showLimit);
    QObject::connect(side, &QComboBox::currentIndexChanged, w, showLimit);
    if (op.process != Process::Thread) g3->addRow(Text::tr("Feed"), feed);
    if (op.process == Process::Contour) { // the finest surface that this feed and this nose can give
        auto* ridges = new QLabel;
        ridges->setObjectName("ridges");
        ridges->setToolTip(Text::tr("The height of the ridges that the nose leaves between two turns: the feed times itself, divided by 8 times the nose radius. The real surface is rougher, because the tool and the part move and the edge wears."));
        g3->addRow(QString(), ridges);
        const auto finest = [=] {
            const Tool t = toolNow();
            const double rz = t.noseRadius > 0 ? feed->value() * feed->value() / (8 * t.noseRadius) * 1000 : 0;
            g3->setRowVisible(ridges, rz > 0 && !t.groove());
            setLook(ridges, feed->value() > t.noseRadius ? "warning" : "dim");
            ridges->setText(Text::tr("Rz %1 µm at best with R%2").arg(num(rz, 1), len(t.noseRadius)));
        };
        QObject::connect(feed, &QDoubleSpinBox::valueChanged, w, finest);
        QObject::connect(tool, &QComboBox::currentIndexChanged, w, finest);
        finest();
    }
    if (canBreak) {
        const auto rows = [=] {
            const bool blade = toolNow().groove(), yes = chips->isChecked() && !blade, along = on->currentIndex() == 0 && (op.process != Process::Rough || finish->isChecked());
            g1->setRowVisible(corners, !blade);
            g1->setRowVisible(cornerSize, !blade && corners->currentIndex() > 0);
            corners->setEnabled(along);
            cornerSize->setEnabled(along);
            g1->setRowVisible(chips, !blade); // the strategies for grooves break the chips in their own way
            for (QWidget* r : std::initializer_list<QWidget*>{chipLength, chipBack, everyMm}) g1->setRowVisible(r, yes);
            const double every = std::max({1.0, 2 * chipBack->value(), chipLength->value() * 1000 * feed->value() / (std::numbers::pi * 50)});
            everyMm->setText(Text::tr("At Ø%1 it lets go every %2.").arg(len(50), lenUnit(std::round(every * 10) / 10)));
        };
        for (QDoubleSpinBox* b : {chipLength, chipBack, feed}) QObject::connect(b, &QDoubleSpinBox::valueChanged, w, rows);
        for (QCheckBox* b : {chips, finish}) QObject::connect(b, &QCheckBox::toggled, w, rows);
        for (QComboBox* b : {corners, on}) QObject::connect(b, &QComboBox::currentIndexChanged, w, rows);
        QObject::connect(tool, &QComboBox::currentIndexChanged, w, rows);
        rows();
    }
    const auto coolants = coolantRows(group(Text::tr("Coolant")), machine, op);
    if (several) right->addWidget(several); // the left side is the higher one
    auto* fromMaterial = new QPushButton;
    fromMaterial->setObjectName("suggestTurn");
    g3->addRow(dataButtons(fromMaterial, mill.kept));
    const auto source = [=] { // the numbers in the tool can change while this is open
        const Tool t = mill.kept.of(toolNow());
        fromMaterial->setText(dataOffer(t, material, op.process));
        fromMaterial->setToolTip(dataSource(t, material, op.process));
    };
    source();
    QObject::connect(tool, &QComboBox::currentIndexChanged, w, source);
    const auto suggested = [=] {
        Operation n = op;
        const Tool t = mill.kept.of(toolNow());
        suggest(n, material);
        if (op.process == Process::Drill && !t.centre.empty()) n.feed = centreFeed(t);
        easeFeed(n, t);
        useToolData(n, t, material);
        speed->setValue(n.cuttingSpeed);
        feed->setValue(n.feed);
        const double d = op.process == Process::Thread ? major->value() : t.kind != ToolKind::Drill ? 0 : t.centre.empty() ? t.diameter : centreMouthOf(t);
        if (d > 0) rpm->setValue(limitNow().held(clearRpm(op.process == Process::Thread ? speedNow() : n.cuttingSpeed, d)));
        maxRpm->setValue(limitNow().held(maxRpm->value()));
    };
    QObject::connect(fromMaterial, &QPushButton::clicked, w, suggested);
    if (op.process == Process::Drill) QObject::connect(tool, &QComboBox::currentIndexChanged, w, suggested); // another drill has another speed, as when it is dragged to the process
    const auto speeds = [=] {
        g3->setRowVisible(speed, css->isChecked());
        g3->setRowVisible(maxRpm, css->isChecked());
        g3->setRowVisible(rpm, !css->isChecked());
        showLimit();
        showSpeed();
    };
    QObject::connect(css, &QCheckBox::toggled, w, speeds);
    speeds();
    const auto read = [=] {
        Operation n = op;
        n.comment = comment->text().toStdString();
        n.toolId = tool->currentData().toInt();
        n.side = static_cast<Side>(side->currentIndex());
        n.approach = shaped ? static_cast<Approach>(approach->currentIndex()) : op.process == Process::Thread ? (toolNow().inside() ? Approach::Inside : Approach::Outside) : op.approach;
        n.limits = {z0.value(), z1.value(), x0.value(), x1.value()};
        n.depthOfCut = depth->value(); n.finishStock = stock->value(); n.xStock = xs->value() / 2; n.zStock = zs->value();
        n.clearance = clr->value(); n.pullOff = pull->value(); n.peck = peck->value(); n.depth = hole->value(); n.cutOffX = cut->value() / 2;
        if (op.process == Process::Drill) { feedStart.read(n); n.peckShort = peckWay->currentIndex() == 0; n.peckRetract = retract->value(); }
        if (op.process == Process::CutOff) { n.slowLast = slow->value(); n.slowFeed = slowFeed->value(); n.slowRpm = slowRpm->value(); n.edgeBreak = edge->value(); }
        n.onLine = shaped ? on->currentIndex() == 1 : op.onLine;
        n.within = shaped ? on->currentIndex() == 2 : op.within;
        if (const bool back = turn->currentIndex() == 1; op.process != Process::Groove && back != op.reverse) n.reverse = n.grooveReverse = back;
        if (ways.read) ways.read(n);
        if (op.process == Process::Groove) {
            n.grooveRough = static_cast<GrooveRough>(grooveRough->currentIndex());
            if (grooveFinish->currentIndex() < 3) n.grooveFinish = static_cast<GrooveFinish>(grooveFinish->currentIndex());
            n.grooveReverse = begin->currentIndex() == 1; n.grooveStock = left_->value(); n.stepover = step->value(); n.zigzag = zigzag->isChecked(); n.rollRadius = roll->value(); n.thinChips = thin->isChecked();
            n.peckFull = peckWay->currentIndex() == 1; n.peckFirst = peckFirst->isChecked(); n.peckRetract = retract->value(); n.firstFeed = firstFeed->value();
        }
        n.finishPass = op.process == Process::Groove ? grooveFinish->currentIndex() < 3 : finish->isChecked(); n.undercuts = under->isChecked(); n.css = css->isChecked(); n.cuttingSpeed = speedNow();
        n.rpm = rpm->value(); n.maxRpm = maxRpm->value(); n.feed = feed->value();
        if (op.process == Process::Rough) {
            n.roughStyle = static_cast<RoughStyle>(style->currentIndex()); n.bothWays = bothWays->isChecked(); n.rampLayers = slopes->isChecked(); n.roundFeed = roundFeed->isChecked();
            n.insertChange = static_cast<InsertChange>(newInsert->currentIndex()); n.insertLength = insertLength->value(); n.insertTime = insertTime->value();
            n.rollRadius = roll->value(); n.thinChips = thin->isChecked(); n.firstFeed = firstFeed->value();
        }
        if (op.process == Process::Contour) { n.cuts = cuts->value(); n.cutStep = apart->value(); n.springCuts = springCuts->value(); n.measure = measure->isChecked(); }
        if (canBreak) { n.corners = static_cast<Corners>(corners->currentIndex()); n.cornerSize = cornerSize->value(); }
        if (canBreak) { n.chipBreak = chips->isChecked(); n.chipLength = chipLength->value(); n.chipRetract = chipBack->value(); }
        n.coolants = coolants();
        n.threadDiameter = major->value(); n.pitch = pitch->value(); n.threadDepth = tdepth->value(); n.firstCut = first->value();
        n.threadAllowance = allow->value(); n.springPasses = spring->value(); n.threadCycle = cycle->isChecked();
        if (op.process == Process::Thread) {
            n.threadForm = static_cast<ThreadForm>(form->currentIndex()); n.threadStarts = starts->value(); n.threadRunOut = runOut->value();
            n.threadRunIn = runIn->value(); n.smallestCut = least->value(); n.flankFree = steeper->value();
            n.flankInfeed = infeed->currentIndex() == 0; n.threadFromShape = fromShape->isChecked();
        }
        return n;
    };
    // ---- What the selected shape decides, as it stands now
    const auto followShape = [=] {
        const auto shape = shapeHere();
        const Limits l = shape ? shape->limits : Limits{};
        const QString open = shape ? Text::tr("No limit") : Text::tr("From the markers");
        z0.otherwise(l.zStart, op.process == Process::Drill ? Text::tr("Front of the stock") : open);
        z1.otherwise(l.zEnd, op.process == Process::CutOff ? Text::tr("Not given") : open);
        x0.otherwise(l.xMin, open);
        x1.otherwise(l.xMax, open);
        found(shape ? shape->diameter : std::nullopt);
        showSpeed();
    };
    followShape();
    // ---- The picture, in the column that has room for it, and the measures in it
    if (TurnPicture::has(op.process)) {
        const bool beside = op.process == Process::Rough || op.process == Process::Groove || op.process == Process::Thread;
        picture->setMinimumHeight(op.process == Process::Thread ? 230 : op.process == Process::Groove ? 150 : 160);
        (beside ? right : left)->addWidget(picture, 1);
        for (const char* name : {"depthOfCut", "pullOff", "finishStock", "xStock", "zStock", "clearance", "cornerSize", "cutStep", "layer", "stepover", "rollRadius", "grooveStock", "peck", "peckRetract", "holeDepth", "mouth", "startDepth",
                                 "slowLast", "edgeBreak", "endDiameter", "zEnd", "threadDepth", "firstCut", "threadAllowance", "pitch", "runIn", "runOut", "entryRadius", "entryLine", "exitRadius", "exitLine", "entry", "exit"})
            picture->explains(w->findChild<QWidget*>(name), name);
        for (const auto& [name, key] : {std::pair{"slowFeed", "slowLast"}, {"entryAngle", "entryRadius"}, {"exitAngle", "exitRadius"}, {"corners", "cornerSize"}}) picture->explains(w->findChild<QWidget*>(name), key);
        picture->follow(read, toolNow);
        const auto redraw = [picture] { picture->update(); };
        for (auto* b : w->findChildren<QDoubleSpinBox*>()) QObject::connect(b, &QDoubleSpinBox::valueChanged, picture, redraw);
        for (auto* b : w->findChildren<QSpinBox*>()) QObject::connect(b, &QSpinBox::valueChanged, picture, redraw);
        for (auto* b : w->findChildren<QComboBox*>()) QObject::connect(b, &QComboBox::currentIndexChanged, picture, redraw);
        for (auto* b : w->findChildren<QCheckBox*>()) QObject::connect(b, &QCheckBox::toggled, picture, redraw);
    } else picture->deleteLater();
    QObject::connect(approach, &QComboBox::currentIndexChanged, w, followShape);
    for (const Limit* l : {&z0, &z1, &x0, &x1}) QObject::connect(l->on, &QCheckBox::toggled, w, followShape);
    left->addStretch(1);
    right->addStretch(1);
    // A form that is only opened gives back the same numbers, also those with more decimals than it shows.
    Sheet<Operation> sheet{w, [read, op, untouched = read()] { const Operation n = read(); return n == untouched && n.toolId == op.toolId ? op : n; }};
    sheet.again = [=] { showLimit(); source(); followShape(); showSpeed(); }; // the machine, the chuck or the tool can change while this is open
    return sheet;
}

QString coolantText(const Machine& m, const Operation& op) {
    QStringList out;
    for (const CoolantUse& u : op.coolants) {
        const auto t = std::ranges::find(m.coolants, u.id, &CoolantType::id);
        out << (t == m.coolants.end() ? QString::fromStdString(u.id) + " ?" : coreText(t->name)) + (u.level.empty() ? QString() : " " + QString::fromStdString(u.level));
    }
    return out.join(" + ");
}

// The pressure steps are typed as text: 10 bar=M100; 20 bar=M101
namespace {
// A speed in a table: a whole number, or nothing when it is not known.
class SpeedCell : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex&) const override {
        auto* b = unitBox(Text::tr(" rpm"), 0);
        b->setParent(parent);
        b->setRange(0, 20000);
        b->setButtonSymbols(QAbstractSpinBox::NoButtons);
        b->setSpecialValueText(Text::tr("Not known"));
        return b;
    }
    void setEditorData(QWidget* editor, const QModelIndex& i) const override { auto* b = static_cast<QDoubleSpinBox*>(editor); b->setValue(i.data().toDouble()); b->selectAll(); }
    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& i) const override {
        auto* b = static_cast<QDoubleSpinBox*>(editor);
        b->interpretText();
        model->setData(i, b->value() > 0 ? QString::number(b->value(), 'f', 0) : QString());
    }
};
// What a new process starts with: one of the words that the row can have. It can still be typed.
class StartCell : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& i) const override {
        auto* b = new QComboBox(parent);
        b->setEditable(true);
        b->addItems({"-", Text::tr("on")});
        for (const QString& t : i.siblingAtColumn(2).data().toString().split(';', Qt::SkipEmptyParts)) if (const QString name = t.section('=', 0, 0).trimmed(); !name.isEmpty()) b->addItem(name);
        return b;
    }
};
} // namespace
Sheet<Machine> machineEditor(const Machine& m) {
    auto* w = new QWidget;
    auto* all = new QVBoxLayout(w);
    all->setContentsMargins(0, 0, 0, 0);
    auto* form = new QFormLayout;
    all->addLayout(form);
    auto* name = new QLineEdit(QString::fromStdString(m.name));
    auto* off = new QLineEdit(QString::fromStdString(m.coolantOff));
    form->addRow(Text::tr("Machine"), name);
    auto* kind = new QComboBox;
    kind->setObjectName("machineKind");
    kind->addItems({Text::tr("Turning and milling"), Text::tr("Turning only"), Text::tr("Milling, 3 axes")});
    kind->setCurrentIndex(static_cast<int>(m.kind));
    form->addRow(Text::tr("Type"), kind);
    auto* post = new QComboBox;
    post->setObjectName("machinePost");
    post->addItems(QDir(postDir()).entryList({"*.lua"}, QDir::Files));
    if (post->findText(QString::fromStdString(m.post)) < 0) post->addItem(QString::fromStdString(m.post));
    post->setCurrentText(QString::fromStdString(m.post));
    post->setToolTip(Text::tr("Chosen for a part together with this machine. Another one can still be chosen in the document."));
    form->addRow(Text::tr("Post processor"), post);
    auto* spindles = new QComboBox;
    spindles->setObjectName("spindles");
    spindles->addItems({Text::tr("One spindle"), Text::tr("Two spindles")});
    spindles->setCurrentIndex(m.spindles - 1);
    auto* between = number(m.spindleDistance, 1, 20000);
    between->setObjectName("spindleDistance");
    between->setEnabled(m.spindles > 1);
    QObject::connect(spindles, &QComboBox::currentIndexChanged, between, [between](int i) { between->setEnabled(i > 0); });
    form->addRow(Text::tr("Spindles"), spindles);
    form->addRow(Text::tr("Between the spindle noses, second spindle at home"), between);
    auto* change = number(m.toolChange, 0, 600, " s", 1);
    change->setObjectName("toolChange");
    change->setToolTip(Text::tr("Only used for the total time of the operations. Measure it on the machine; 10 s is a guess."));
    form->addRow(Text::tr("Time for a tool change"), change);
    auto* tabs = new QTabWidget;
    all->addWidget(tabs);
    auto* chuckTab = new QWidget;
    auto* chuckAll = new QVBoxLayout(chuckTab);
    auto* chucks = new QTableWidget(0, 7);
    chucks->setObjectName("chucks");
    const auto inUnit = [](const QString& t) { return t + " (" + lengthUnit() + ")"; };
    chucks->setHorizontalHeaderLabels({Text::tr("Chuck"), inUnit(Text::tr("Diameter")), inUnit(Text::tr("Height")), inUnit(Text::tr("Through hole")), Text::tr("Main spindle"), Text::tr("Second spindle"), Text::tr("Largest rpm")});
    chucks->horizontalHeaderItem(2)->setToolTip(Text::tr("From the spindle nose to the front of the chuck, without the jaws."));
    chucks->verticalHeader()->hide();
    chucks->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    chucks->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents); // the longest heading
    chucks->setItemDelegateForColumn(6, new SpeedCell(chucks));
    const auto addChuck = [chucks](const ChuckType& t) {
        const int r = chucks->rowCount();
        chucks->insertRow(r);
        const auto put = [&](int c, const QString& s) { auto* i = new QTableWidgetItem(s); chucks->setItem(r, c, i); return i; };
        put(0, QString::fromStdString(t.name))->setData(Qt::UserRole, QString::fromStdString(t.id));
        // The measure itself is kept beside the text, so that one nobody touches is not rounded.
        for (const auto& [c, v] : {std::pair{1, t.diameter}, {2, t.height}, {3, t.bore}}) put(c, len(v))->setData(Qt::UserRole, v);
        for (const auto& [c, on] : {std::pair{4, t.main}, {5, t.second}}) {
            auto* i = put(c, QString());
            i->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            i->setCheckState(on ? Qt::Checked : Qt::Unchecked);
        }
        put(6, t.maxRpm > 0 ? num(t.maxRpm, 0) : QString())->setToolTip(Text::tr("Read it on the chuck. Empty means that it is not known, and then it is not checked."));
    };
    for (const ChuckType& t : m.chucks) addChuck(t);
    QObject::connect(chucks, &QTableWidget::cellChanged, w, [chucks](int r, int c) { // a sum becomes its number, and what cannot be read is the old one again
        if (c < 1 || c > 3) return;
        auto* i = chucks->item(r, c);
        const QString t = i->text().trimmed();
        const double was = i->data(Qt::UserRole).toDouble();
        if (t == len(was)) return;
        const auto typed = t.isEmpty() ? std::optional(0.0) : sumOf(t);
        const QSignalBlocker quiet(chucks);
        const double v = typed && *typed >= 0 && typedLength(*typed) <= 5000 ? typedLength(*typed) : was;
        i->setData(Qt::UserRole, v);
        i->setText(len(v));
    });
    chuckAll->addWidget(chucks);
    auto* chuckNote = new QLabel(Text::tr("Tick the spindles each chuck can be mounted on. Only those can be chosen in the document, and the first one is chosen for a new part. The measures are typical ones; correct them after your own chucks."));
    chuckNote->setWordWrap(true);
    chuckAll->addWidget(chuckNote);
    auto* chuckRow = new QHBoxLayout;
    chuckAll->addLayout(chuckRow);
    auto* addButton = new QPushButton(Text::tr("Add")), *removeButton = new QPushButton(Text::tr("Remove"));
    QObject::connect(addButton, &QPushButton::clicked, w, [chucks, addChuck] {
        int n = 1;
        const auto used = [&] { for (int r = 0; r < chucks->rowCount(); ++r) if (chucks->item(r, 0)->data(Qt::UserRole).toString() == "k" + QString::number(n)) return true; return false; };
        while (used()) ++n;
        addChuck({"k" + std::to_string(n), Text::tr("New chuck").toStdString(), 254, 100, 75, true, true});
    });
    QObject::connect(removeButton, &QPushButton::clicked, w, [chucks] { if (chucks->currentRow() >= 0) chucks->removeRow(chucks->currentRow()); });
    chuckRow->addWidget(addButton);
    chuckRow->addWidget(removeButton);
    chuckRow->addStretch(1);
    auto* coolantTab = new QWidget;
    tabs->addTab(coolantTab, Text::tr("Coolant"));
    tabs->addTab(chuckTab, Text::tr("Chucks"));
    auto* axisTab = new QWidget;
    auto* af = new QFormLayout(axisTab);
    const auto known = [&](const char* id, double v, double hi, const QString& unit, int decimals) { auto* b = number(v, 0, hi, unit, decimals); b->setObjectName(id); b->setSpecialValueText(Text::tr("Not known")); return b; };
    auto *tx = known("travelX", m.travel[0], 20000, " mm", 1), *ty = known("travelY", m.travel[1], 20000, " mm", 1), *tz = known("travelZ", m.travel[2], 20000, " mm", 1);
    auto* rapid = number(m.rapid, 0.1, 200, " m/min", 1);
    rapid->setObjectName("rapid");
    rapid->setToolTip(Text::tr("Only used for the time. Short moves never reach the full speed, so a lower value than the one of the machine is nearer the truth."));
    auto* rpm = known("millRpm", m.millRpm, 100000, Text::tr(" rpm"), 0);
    auto *mainMost = known("mainRpm", m.turnRpm[0], 20000, Text::tr(" rpm"), 0), *secondMost = known("secondRpm", m.turnRpm[1], 20000, Text::tr(" rpm"), 0);
    for (QDoubleSpinBox* b : {mainMost, secondMost}) b->setToolTip(Text::tr("Operations that turn faster become red. The limits of the chucks are in their own tab, and the one for how the work is held is in the document."));
    auto* taper = new QLineEdit(QString::fromStdString(m.taper));
    taper->setObjectName("taper");
    taper->setPlaceholderText(Text::tr("for example %1").arg("BT40"));
    auto* places = integer(m.toolPlaces, 0, 999);
    places->setObjectName("toolPlaces");
    places->setSpecialValueText(Text::tr("Not known"));
    auto *bx = known("tableX", m.tableX, 20000, " mm", 1), *by = known("tableY", m.tableY, 20000, " mm", 1);
    af->addRow(Text::tr("Travel in X"), tx);
    af->addRow(Text::tr("Travel in Y"), ty);
    af->addRow(Text::tr("Travel in Z"), tz);
    af->addRow(Text::tr("Rapid speed"), rapid);
    af->addRow(Text::tr("Main spindle, at most"), mainMost);
    af->addRow(Text::tr("Second spindle, at most"), secondMost);
    af->addRow(Text::tr("Milling spindle, at most"), rpm);
    af->addRow(Text::tr("Tool holder"), taper);
    af->addRow(Text::tr("Places in the magazine"), places);
    af->addRow(Text::tr("Table, length"), bx);
    af->addRow(Text::tr("Table, width"), by);
    tabs->insertTab(0, axisTab, Text::tr("Axes and spindle"));
    auto* checkTab = new QWidget;
    auto* cf = new QFormLayout(checkTab);
    auto* checks = new QCheckBox(Text::tr("The machine can check the milling tools"));
    checks->setObjectName("toolCheck");
    checks->setChecked(m.toolCheck.on);
    const auto codeBox = [](const char* id, const std::string& now) { auto* b = new QLineEdit(QString::fromStdString(now)); b->setObjectName(id); return b; };
    auto *before = codeBox("checkBefore", m.toolCheck.before), *code = codeBox("checkCode", m.toolCheck.code), *after = codeBox("checkAfter", m.toolCheck.after);
    auto* differ = number(m.toolCheck.tolerance, 0.001, 99);
    differ->setObjectName("checkTolerance");
    differ->setToolTip(Text::tr("What a new process starts with. It can be changed in each operation."));
    auto* checkWrong = new QLabel;
    checkWrong->setObjectName("checkProblem");
    checkWrong->setWordWrap(true);
    setLook(checkWrong, "problem");
    auto* checkNote = new QLabel(Text::tr("Gives every milling operation a tick for the tool check, and a field for E. The check comes after the last operation with the tool, before the next tool change. The tool goes home first, with the spindle and the coolant off and B at 0, and home again afterwards. That part is in the post processor."));
    checkNote->setWordWrap(true);
    cf->addRow(checks);
    cf->addRow(Text::tr("Code before the check"), before);
    cf->addRow(Text::tr("The check, without E"), code);
    cf->addRow(Text::tr("Code after the check"), after);
    cf->addRow(Text::tr("Largest difference (E)"), differ);
    cf->addRow(checkWrong);
    cf->addRow(checkNote);
    const auto plainCode = [](const QLineEdit* b) { return b->text().remove(' ').toUpper(); };
    const auto checkCodes = [=] {
        static const QRegularExpression codes(QStringLiteral("^(M\\d+)*$")), line(QStringLiteral("^G\\d+(\\.\\d+)?([A-DF-Z]-?(\\d+\\.?\\d*|\\.\\d+))*$"));
        for (QWidget* b : std::initializer_list<QWidget*>{before, code, after, differ}) b->setEnabled(checks->isChecked());
        QStringList troubles;
        for (const QLineEdit* b : {before, after}) if (!codes.match(plainCode(b)).hasMatch()) troubles << Text::tr("%1: the code must be M and a number.").arg(b->text());
        if (!line.match(plainCode(code)).hasMatch()) troubles << Text::tr("The check must be a G code with its numbers, and without E. E comes from the operation.");
        checkWrong->setText(troubles.join('\n'));
        checkWrong->setVisible(checks->isChecked() && !troubles.isEmpty());
    };
    QObject::connect(checks, &QCheckBox::toggled, checkTab, checkCodes);
    for (QLineEdit* b : {before, code, after}) QObject::connect(b, &QLineEdit::textChanged, checkTab, checkCodes);
    checkCodes();
    tabs->addTab(checkTab, Text::tr("Tool check"));
    auto* smoothTab = new QWidget;
    auto* mf = new QFormLayout(smoothTab);
    auto* smooths = new QCheckBox(Text::tr("The control can smooth the path in milling"));
    smooths->setObjectName("smoothing");
    smooths->setChecked(m.smoothing.on);
    auto *smoothOn = codeBox("smoothingCode", m.smoothing.code), *smoothOff = codeBox("smoothingOff", m.smoothing.off);
    smoothOn->setToolTip(Text::tr("Put # where the number of the strategy is to be. Without # there is no number to choose in the operations."));
    smoothOff->setToolTip(Text::tr("Written after the last cut of the operation. Empty when the control does not need one."));
    const auto whole = [](const char* id, int now) { auto* b = new WholeBox; b->setObjectName(id); b->setRange(0, 9999); b->setValue(now); return b; };
    auto *least = whole("smoothingFirst", m.smoothing.first), *most = whole("smoothingLast", m.smoothing.last), *usual = whole("smoothingUsual", m.smoothing.usual);
    auto* smoothWrong = new QLabel;
    smoothWrong->setObjectName("smoothingProblem");
    smoothWrong->setWordWrap(true);
    setLook(smoothWrong, "problem");
    auto* smoothNote = new QLabel(Text::tr("Gives every milling operation a tick for it. The code comes after the approach, and the other one after the last cut. Turning does not get it.\n\nSuch codes are G61.1P# and G64 on Mazak, G5.1Q1R# and G5.1Q0 on Fanuc, and G187P# and G187 on Haas. Some of them are options, so look in the manual of the control."));
    smoothNote->setWordWrap(true);
    mf->addRow(smooths);
    mf->addRow(Text::tr("Code to turn it on"), smoothOn);
    mf->addRow(Text::tr("Code to turn it off"), smoothOff);
    mf->addRow(Text::tr("Smallest number"), least);
    mf->addRow(Text::tr("Largest number"), most);
    mf->addRow(Text::tr("New processes start with"), usual);
    mf->addRow(smoothWrong);
    mf->addRow(smoothNote);
    const auto smoothCodes = [=] {
        static const QRegularExpression line(QStringLiteral("^([A-Z]-?(\\d+\\.?\\d*|\\.\\d+|#))+$"));
        const QString on = plainCode(smoothOn), off_ = plainCode(smoothOff);
        for (QWidget* b : std::initializer_list<QWidget*>{smoothOn, smoothOff}) b->setEnabled(smooths->isChecked());
        for (QWidget* b : std::initializer_list<QWidget*>{least, most, usual}) b->setEnabled(smooths->isChecked() && on.contains('#'));
        QStringList troubles;
        if (!line.match(on).hasMatch() || on.count('#') > 1) troubles << Text::tr("The code must be letters with numbers, such as G61.1P#, with # once at most.");
        if (!off_.isEmpty() && (!line.match(off_).hasMatch() || off_.contains('#'))) troubles << Text::tr("The code that turns it off must be letters with numbers, such as G64.");
        if (on.contains('#') && (most->value() < least->value() || usual->value() < least->value() || usual->value() > most->value())) troubles << Text::tr("The number that new processes start with must be between the smallest and the largest.");
        smoothWrong->setText(troubles.join('\n'));
        smoothWrong->setVisible(smooths->isChecked() && !troubles.isEmpty());
    };
    QObject::connect(smooths, &QCheckBox::toggled, smoothTab, smoothCodes);
    for (QLineEdit* b : {smoothOn, smoothOff}) QObject::connect(b, &QLineEdit::textChanged, smoothTab, smoothCodes);
    for (QSpinBox* b : std::initializer_list<QSpinBox*>{least, most, usual}) QObject::connect(b, &QSpinBox::valueChanged, smoothTab, smoothCodes);
    smoothCodes();
    tabs->addTab(smoothTab, Text::tr("Smoothing"));
    const auto suit = [=] {
        const int k = kind->currentIndex();
        const bool mill = k == static_cast<int>(MachineKind::Mill), lathe = k == static_cast<int>(MachineKind::Lathe);
        tabs->setTabVisible(tabs->indexOf(chuckTab), !mill);
        tabs->setTabVisible(tabs->indexOf(checkTab), !lathe);
        tabs->setTabVisible(tabs->indexOf(smoothTab), !lathe);
        form->setRowVisible(spindles, !mill);
        form->setRowVisible(between, !mill);
        for (QWidget* b : {static_cast<QWidget*>(rpm), static_cast<QWidget*>(taper)}) af->setRowVisible(b, !lathe);
        af->setRowVisible(ty, !lathe);
        af->setRowVisible(mainMost, !mill);
        af->setRowVisible(secondMost, !mill && spindles->currentIndex() > 0);
        for (QWidget* b : {bx, by}) af->setRowVisible(b, mill);
        if (mill) spindles->setCurrentIndex(0);
    };
    QObject::connect(kind, &QComboBox::currentIndexChanged, w, suit);
    QObject::connect(spindles, &QComboBox::currentIndexChanged, w, suit);
    suit();
    tabs->setObjectName("machineTabs");
    all = new QVBoxLayout(coolantTab);
    form = new QFormLayout;
    all->addLayout(form);
    form->addRow(Text::tr("All coolant off"), off);
    auto* table = new QTableWidget(0, 4);
    table->setObjectName("coolants");
    table->setHorizontalHeaderLabels({Text::tr("Coolant"), Text::tr("Code"), Text::tr("Pressure steps"), Text::tr("New processes")});
    table->verticalHeader()->hide();
    table->setMinimumSize(720, 180);
    for (const auto& [c, width] : {std::pair{0, 220}, {1, 70}, {3, 120}}) table->setColumnWidth(c, width);
    table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    // All pressure steps are shown, on as many lines as they need.
    table->setWordWrap(true);
    table->verticalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    const auto add = [table](const CoolantType& t) {
        const int r = table->rowCount();
        table->insertRow(r);
        const auto put = [&](int c, const QString& s) { auto* i = new QTableWidgetItem(s); i->setToolTip(s); table->setItem(r, c, i); return i; };
        auto* first = put(0, coreText(t.name));
        first->setData(Qt::UserRole, QString::fromStdString(t.id));
        first->setData(Qt::UserRole + 1, QString::fromStdString(t.name));
        put(1, QString::fromStdString(t.code));
        QStringList levels;
        for (const CoolantLevel& l : t.levels) levels << QString::fromStdString(l.name + "=" + l.code);
        put(2, levels.join("; "));
        put(3, !t.standard ? QString("-") : t.standardLevel.empty() ? Text::tr("on") : QString::fromStdString(t.standardLevel));
    };
    for (const CoolantType& t : m.coolants) add(t);
    all->addWidget(table);
    // What is written wrong would be left out without a word, and then the program has no code for it.
    auto* wrong = new QLabel;
    wrong->setObjectName("coolantProblem");
    wrong->setWordWrap(true);
    setLook(wrong, "problem");
    all->addWidget(wrong);
    const auto check = [table, wrong] {
        static const QRegularExpression code(QStringLiteral("^(M\\d+)+$"), QRegularExpression::CaseInsensitiveOption);
        const auto good = [](QString t) { return code.match(t.remove(' ')).hasMatch(); };
        const QSignalBlocker quiet(table);
        QStringList troubles;
        for (int r = 0; r < table->rowCount(); ++r) {
            if (!table->item(r, 0) || !table->item(r, 1) || !table->item(r, 2) || !table->item(r, 3)) return; // the row is being made
            const auto text = [&](int c) { return table->item(r, c)->text().trimmed(); };
            const auto mark = [&](int c, const QString& trouble) {
                table->item(r, c)->setData(Qt::ForegroundRole, trouble.isEmpty() ? QVariant() : QBrush(theme().error));
                table->item(r, c)->setToolTip(trouble.isEmpty() ? text(c) : trouble);
                if (!trouble.isEmpty()) troubles << (text(0).isEmpty() ? QString::number(r + 1) : text(0)) + ": " + trouble;
            };
            mark(1, good(text(1)) ? QString() : Text::tr("The code must be M and a number."));
            QStringList steps;
            QString trouble;
            for (const QString& one : text(2).split(';', Qt::SkipEmptyParts)) {
                const QString t = one.trimmed(), step = t.section('=', 0, 0).trimmed();
                if (t.isEmpty()) continue;
                if (trouble.isEmpty()) trouble = !t.contains('=') ? Text::tr("= and a code are missing after %1.").arg(t) : step.isEmpty() ? Text::tr("The name of the step is missing before %1.").arg(t) : good(t.section('=', 1)) ? QString() : Text::tr("The code after %1= must be M and a number, and there must be ; before the next step.").arg(step);
                steps << step;
            }
            mark(2, trouble);
            const QString start = text(3);
            const bool usable = start.isEmpty() || start == "-" || start.compare(Text::tr("on"), Qt::CaseInsensitive) == 0 || start.compare("on", Qt::CaseInsensitive) == 0 || steps.contains(start, Qt::CaseInsensitive);
            mark(3, usable ? QString() : Text::tr("There is no pressure step called %1. Write -, %2, or one of the steps.").arg(start, Text::tr("on")));
        }
        wrong->setText(troubles.join('\n'));
        wrong->setVisible(!troubles.isEmpty());
    };
    QObject::connect(table, &QTableWidget::itemChanged, wrong, check);
    QObject::connect(table->model(), &QAbstractItemModel::rowsRemoved, wrong, check);
    check();
    table->setItemDelegateForColumn(3, new StartCell(table));
    auto* note = new QLabel(Text::tr("Pressure steps are written as 10 bar=M100; 20 bar=M101. The last column says what a new process starts with: - for nothing, on, or a pressure step. The program has the coolants in the order of the table."));
    note->setWordWrap(true);
    all->addWidget(note);
    auto* row = new QHBoxLayout;
    all->addLayout(row);
    const auto button = [&](const QString& t, auto f) { auto* b = new QPushButton(t); QObject::connect(b, &QPushButton::clicked, w, f); row->addWidget(b); };
    button(Text::tr("Add"), [table, add] {
        int n = 1;
        const auto used = [&] { for (int r = 0; r < table->rowCount(); ++r) if (table->item(r, 0)->data(Qt::UserRole).toString() == "c" + QString::number(n)) return true; return false; };
        while (used()) ++n;
        add({"c" + std::to_string(n), Text::tr("New coolant").toStdString(), "M", {}, false, {}});
    });
    button(Text::tr("Remove"), [table] { if (table->currentRow() >= 0) table->removeRow(table->currentRow()); });
    button(Text::tr("Move up"), [table] {
        const int r = table->currentRow();
        if (r < 1) return;
        for (int c = 0; c < 4; ++c) { auto *a = table->takeItem(r, c), *b = table->takeItem(r - 1, c); table->setItem(r - 1, c, a); table->setItem(r, c, b); }
        table->setCurrentCell(r - 1, 0);
    });
    row->addStretch(1);
    const auto read = [=] {
        Machine n{name->text().trimmed().toStdString(), off->text().trimmed().toUpper().toStdString(), {}, 2, 1500, {}};
        n.kind = static_cast<MachineKind>(kind->currentIndex());
        n.travel = {tx->value(), ty->value(), tz->value()};
        n.rapid = rapid->value();
        n.millRpm = rpm->value();
        n.turnRpm = {mainMost->value(), secondMost->value()};
        n.taper = taper->text().trimmed().toStdString();
        n.toolPlaces = places->value();
        n.tableX = bx->value();
        n.tableY = by->value();
        n.post = post->currentText().toStdString();
        n.spindles = spindles->currentIndex() + 1;
        n.spindleDistance = between->value();
        n.toolChange = change->value();
        n.smoothing = {smooths->isChecked(), plainCode(smoothOn).toStdString(), plainCode(smoothOff).toStdString(), least->value(), most->value(), usual->value()};
        n.toolCheck = {checks->isChecked(), plainCode(before).toStdString(), plainCode(code).toStdString(), plainCode(after).toStdString(), differ->value()};
        for (int r = 0; r < chucks->rowCount(); ++r) {
            const auto value = [&](int c) { return chucks->item(r, c)->data(Qt::UserRole).toDouble(); };
            const auto ticked = [&](int c) { return chucks->item(r, c)->checkState() == Qt::Checked; };
            n.chucks.push_back({chucks->item(r, 0)->data(Qt::UserRole).toString().toStdString(), chucks->item(r, 0)->text().trimmed().toStdString(), value(1), value(2), value(3), ticked(4), ticked(5), chucks->item(r, 6)->text().toDouble()});
        }
        for (int r = 0; r < table->rowCount(); ++r) {
            const auto text = [&](int c) { return table->item(r, c)->text().trimmed(); };
            CoolantType t;
            t.id = table->item(r, 0)->data(Qt::UserRole).toString().toStdString();
            t.name = table->item(r, 0)->data(Qt::UserRole + 1).toString().toStdString();
            if (text(0) != coreText(t.name)) t.name = text(0).toStdString(); // an untouched name keeps its translation
            t.code = text(1).remove(' ').toUpper().toStdString();
            for (const QString& s : text(2).split(';', Qt::SkipEmptyParts)) if (s.contains('=')) t.levels.push_back({s.section('=', 0, 0).trimmed().toStdString(), s.section('=', 1).remove(' ').toUpper().toStdString()});
            const QString standard = text(3);
            t.standard = !standard.isEmpty() && standard != "-";
            for (const CoolantLevel& l : t.levels) if (t.standard && QString::fromStdString(l.name).compare(standard, Qt::CaseInsensitive) == 0) t.standardLevel = l.name;
            n.coolants.push_back(std::move(t));
        }
        return n;
    };
    return {w, read};
}

std::optional<MoveValues> askMove(QWidget* parent, const QString& planeName) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Move and rotate"));
    auto* form = new QFormLayout(&d);
    auto* note = new QLabel(Text::tr("The axes H, V and D belong to the coordinate system %1. D is straight out of the plane.").arg(planeName));
    note->setWordWrap(true);
    form->addRow(note);
    const QString deg = QStringLiteral("°");
    std::array<QDoubleSpinBox*, 6> b{number(0), number(0), number(0), number(0, -360, 360, deg), number(0, -360, 360, deg), number(0, -360, 360, deg)};
    form->addRow(Text::tr("Move along H"), b[0]);
    form->addRow(Text::tr("Move along V"), b[1]);
    form->addRow(Text::tr("Move along D"), b[2]);
    form->addRow(Text::tr("Turn around H"), b[3]);
    form->addRow(Text::tr("Turn around V"), b[4]);
    form->addRow(Text::tr("Turn around D"), b[5]);
    auto* copies = integer(0, 0, 500);
    form->addRow(Text::tr("Copies (0 = move the original)"), copies);
    form->addRow(buttons(&d));
    if (d.exec() != QDialog::Accepted) return {};
    MoveValues v;
    for (std::size_t i = 0; i < 3; ++i) { v.offset[i] = b[i]->value(); v.angle[i] = b[i + 3]->value(); }
    v.copies = copies->value();
    return v;
}

bool editPlane(QWidget* parent, cad::Plane& p, bool diameters) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Coordinate system"));
    auto* form = new QFormLayout(&d);
    auto* name = new QLineEdit(QString::fromStdString(p.name));
    auto* preset = new QComboBox;
    preset->addItems({Text::tr("Keep the directions"), Text::tr("ZX, lathe plane"), Text::tr("XY, end face"), Text::tr("ZY, from the side")});
    const QString deg = QStringLiteral("°");
    // X is typed the way the part shows it. The plane itself has the radius, and keeps it unrounded when nothing is typed.
    const double across = diameters ? 2 : 1;
    auto* x = number(p.origin.X() * across, -20000, 20000), *y = number(p.origin.Y()), *z = takes(number(p.origin.Z()), Takes::Z);
    x->setObjectName("originX");
    takes(x, diameters ? Takes::Diameter : Takes::Radius);
    if (diameters) x->setToolTip(Text::tr("The diameter that the origin is on. With a minus it is on the other side of the centre line."));
    const double shown = x->value();
    auto* rh = number(0, -360, 360, deg), *rv = number(0, -360, 360, deg), *rd = number(0, -360, 360, deg), *off = number(0);
    form->addRow(Text::tr("Name"), name);
    form->addRow(Text::tr("Directions"), preset);
    form->addRow(diameters ? Text::tr("Origin X⌀") : Text::tr("Origin X (radius)"), x);
    form->addRow(Text::tr("Origin Y"), y);
    form->addRow(Text::tr("Origin Z"), z);
    form->addRow(Text::tr("Turn around H"), rh);
    form->addRow(Text::tr("Turn around V"), rv);
    form->addRow(Text::tr("Turn around D"), rd);
    form->addRow(Text::tr("Move along D"), off);
    form->addRow(buttons(&d));
    if (d.exec() != QDialog::Accepted) return false;
    switch (preset->currentIndex()) {
    case 1: p.h = gp_Dir(0, 0, 1); p.v = gp_Dir(1, 0, 0); break;
    case 2: p.h = gp_Dir(1, 0, 0); p.v = gp_Dir(0, 1, 0); break;
    case 3: p.h = gp_Dir(0, 0, 1); p.v = gp_Dir(0, 1, 0); break;
    default: break;
    }
    p.origin = gp_Pnt(x->value() == shown ? p.origin.X() : x->value() / across, y->value(), z->value());
    const auto turn = [&p](const gp_Dir& axis, double a) { const gp_Ax1 ax(gp_Pnt(0, 0, 0), axis); p.h.Rotate(ax, radians(a)); p.v.Rotate(ax, radians(a)); };
    if (rh->value() != 0) turn(p.h, rh->value());
    if (rv->value() != 0) turn(p.v, rv->value());
    if (rd->value() != 0) turn(p.normal(), rd->value());
    p.origin.Translate(gp_Vec(p.normal()) * off->value());
    if (!name->text().trimmed().isEmpty()) p.name = name->text().trimmed().toStdString();
    return true;
}

bool editSettings(QWidget* parent) {
    QSettings s;
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Settings"));
    auto* form = new QFormLayout(&d);
    auto* lang = new QComboBox;
    lang->addItem("Norsk", "nb");
    lang->addItem("English", "en");
    lang->setCurrentIndex(std::max(0, lang->findData(s.value("language", "nb"))));
    auto* editor = new QComboBox;
    editor->addItem(Text::tr("Built-in editor"), "builtin");
    editor->addItem("ChipHappens", "chiphappens");
    editor->addItem(Text::tr("Default program for the file type"), "system");
    editor->addItem(Text::tr("Other program"), "custom");
    editor->setCurrentIndex(std::max(0, editor->findData(editorChoice())));
    auto* chip = new QLineEdit(s.value("chiphappens", findChipHappens()).toString());
    auto* custom = new QLineEdit(s.value("customEditor").toString());
    custom->setPlaceholderText("notepad++ {file}");
    const auto browse = [&](QLineEdit* target) {
        auto* b = new QPushButton(Text::tr("Browse…"));
        QObject::connect(b, &QPushButton::clicked, &d, [&d, target] {
            const QString f = QFileDialog::getOpenFileName(&d, Text::tr("Choose a program"), target->text());
            if (!f.isEmpty()) target->setText(f.contains(' ') ? '"' + f + '"' : f);
        });
        return b;
    };
    auto* level = new QComboBox;
    level->addItems({Text::tr("Level 1 (simple)"), Text::tr("Level 2 (everything)")});
    level->setCurrentIndex(s.value("level", 2).toInt() - 1);
    auto* comments = check(Text::tr("Write comments for each operation"), s.value("comments", true).toBool());
    auto* send = new QLineEdit(s.value("sendFolder").toString());
    auto* card = check(Text::tr("Draw with the NVIDIA card"), s.value("fastCard", true).toBool());
    card->setObjectName("fastCard");
    card->setToolTip(Text::tr("On a computer with two graphics cards the view rotates more evenly with the faster one, but it uses more power. It counts from the next time NordCAM is started. Help > About tells which card draws now."));
    form->addRow(Text::tr("Language"), lang);
    form->addRow(Text::tr("Interface"), level);
    form->addRow(Text::tr("Graphics card"), card);
    form->setRowVisible(card, hasFastGraphicsCard());
    form->addRow(Text::tr("Posted programs"), comments);
    form->addRow(Text::tr("Open posted programs in"), editor);
    auto* chipRow = rowWidget({browse(chip), chip});
    auto* customRow = rowWidget({browse(custom), custom});
    auto* folder = new QPushButton(Text::tr("Browse…"));
    QObject::connect(folder, &QPushButton::clicked, &d, [&d, send] { const QString f = QFileDialog::getExistingDirectory(&d, Text::tr("Folder of the machine"), send->text()); if (!f.isEmpty()) send->setText(f); });
    form->addRow(Text::tr("Folder of the machine"), rowWidget({folder, send}));
    form->addRow("ChipHappens", chipRow);
    form->addRow(Text::tr("Other program"), customRow);
    auto* note = new QLabel(Text::tr("{file} is replaced by the file name. Without it, the file name is added last."));
    note->setWordWrap(true);
    form->addRow(note);
    const auto rows = [&] {
        form->setRowVisible(chipRow, editor->currentData() == "chiphappens");
        form->setRowVisible(customRow, editor->currentData() == "custom");
        form->setRowVisible(note, editor->currentData() == "custom");
    };
    QObject::connect(editor, &QComboBox::currentIndexChanged, &d, rows);
    rows();
    form->addRow(buttons(&d));
    if (d.exec() != QDialog::Accepted) return false;
    s.setValue("language", lang->currentData());
    s.setValue("level", level->currentIndex() + 1);
    s.setValue("comments", comments->isChecked());
    if (hasFastGraphicsCard()) s.setValue("fastCard", card->isChecked());
    s.setValue("sendFolder", send->text());
    s.setValue("editor", editor->currentData());
    s.setValue("chiphappens", chip->text());
    s.setValue("customEditor", custom->text());
    return true;
}
