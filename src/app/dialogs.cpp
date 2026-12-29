#include "dialogs.hpp"
#include "editor.hpp"
#include "icons.hpp"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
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
    auto* b = new QDoubleSpinBox;
    b->setDecimals(decimals);
    b->setRange(lo, hi);
    b->setSuffix(unit);
    b->setValue(v);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setAccelerated(true);
    return b;
}
QSpinBox* integer(int v, int lo, int hi) { auto* b = new QSpinBox; b->setRange(lo, hi); b->setValue(v); return b; }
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
        QObject::connect(on, &QCheckBox::toggled, box, &QWidget::setEnabled);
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
    QDialog d(parent);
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

QString processName(Process p) {
    switch (p) {
    case Process::Rough: return Text::tr("Rough");
    case Process::Contour: return Text::tr("Contour");
    case Process::Groove: return Text::tr("Groove");
    case Process::Thread: return Text::tr("Thread");
    case Process::Drill: return Text::tr("Holes");
    case Process::CutOff: return Text::tr("Cut off");
    case Process::Code: return Text::tr("Add G-code");
    }
    return {};
}
QString approachName(Approach a) { return a == Approach::Outside ? Text::tr("Outside (OD)") : a == Approach::Inside ? Text::tr("Inside (ID)") : Text::tr("Front face"); }
QString toolKindName(ToolKind k) {
    switch (k) {
    case ToolKind::Outside: return Text::tr("Outside turning");
    case ToolKind::Inside: return Text::tr("Boring bar");
    case ToolKind::Groove: return Text::tr("Outside groove / cut off");
    case ToolKind::GrooveInside: return Text::tr("Inside groove");
    case ToolKind::Thread: return Text::tr("Outside thread");
    case ToolKind::ThreadInside: return Text::tr("Inside thread");
    case ToolKind::Drill: return Text::tr("Drill");
    }
    return {};
}

// Cautious starting values for coated carbide; the insert maker's table wins.
const std::vector<Material>& materials() {
    static std::vector<Material> m;
    m = {{Text::tr("Unalloyed steel"), 220, 260, 120, 90, 0.3}, {Text::tr("Alloyed steel"), 180, 220, 100, 75, 0.3}, {Text::tr("Tool steel"), 130, 160, 70, 55, 0.25},
         {Text::tr("Stainless steel"), 130, 160, 80, 55, 0.25}, {Text::tr("Cast iron"), 180, 220, 100, 85, 0.3}, {Text::tr("Aluminium"), 500, 700, 200, 200, 0.3},
         {Text::tr("Brass and bronze"), 250, 320, 150, 120, 0.25}, {Text::tr("Titanium"), 50, 65, 35, 30, 0.2}, {Text::tr("Heat-resistant alloy"), 35, 45, 25, 20, 0.2}, {Text::tr("Plastic"), 300, 400, 150, 120, 0.25}};
    return m;
}
void suggest(Operation& op, int material) {
    const Material& m = materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))];
    op.cuttingSpeed = op.process == Process::Contour ? m.finish : op.process == Process::Thread ? m.thread : op.process == Process::Drill ? m.drill : op.process == Process::Rough ? m.rough : m.rough * 0.6;
    op.feed = op.process == Process::Contour ? 0.12 : op.process == Process::Rough ? m.feed : op.process == Process::Drill ? 0.12 : 0.1;
}

namespace {
// The stock and the finished part as the numbers describe them.
class StockPicture : public QWidget {
public:
    std::function<Setup()> value;
    StockPicture() { setMinimumSize(300, 130); }
    void paintEvent(QPaintEvent*) override {
        const Setup s = value();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const double total = s.faceAllowance + s.partLength + s.backAllowance, k = std::min((width() - 20) / std::max(1.0, total), (height() - 20) / std::max(1.0, s.stockDiameter));
        const double right = (width() + total * k) / 2, mid = height() / 2.0, z0 = right - s.faceAllowance * k;
        p.setPen(QPen(QColor("#4a5a68"), 1.5));
        p.setBrush(QColor("#c4cdd5"));
        p.drawRect(QRectF(right - total * k, mid - s.stockDiameter * k / 2, total * k, s.stockDiameter * k));
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#8fb4d6"));
        p.drawRect(QRectF(z0 - s.partLength * k, mid - s.stockDiameter * k / 2 + 1, s.partLength * k, s.stockDiameter * k - 2));
        if (s.stockBore > 0) { p.setBrush(QColor("#eef2f5")); p.drawRect(QRectF(right - total * k, mid - s.stockBore * k / 2, total * k, s.stockBore * k)); }
        p.setPen(QPen(QColor("#4a5a68"), 1, Qt::DashDotLine));
        p.drawLine(QPointF(4, mid), QPointF(width() - 4, mid));
        p.setPen(QPen(QColor("#c0392b"), 2));
        p.drawLine(QPointF(z0, 6), QPointF(z0, height() - 6));
        p.drawText(QPointF(z0 + 3, 14), "Z0");
    }
};
} // namespace

Sheet<Setup> setupEditor(const Setup& s, const QStringList& posts, const FileButtons& files) {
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
    post->setCurrentText(s.post);
    auto* material = new QComboBox;
    for (const Material& m : materials()) material->addItem(m.name);
    material->setCurrentIndex(s.material);
    gf->addRow(Text::tr("Part name"), name);
    gf->addRow(Text::tr("Program number"), prog);
    gf->addRow(Text::tr("Machine"), post);
    gf->addRow(Text::tr("Material"), material);
    auto* unit = new QLabel(Text::tr("Millimetres"));
    gf->addRow(Text::tr("Unit"), unit);
    gl->addLayout(gf, 1);
    auto* fb = new QVBoxLayout;
    const auto file = [&](const QString& t, const std::function<void()>& f) { auto* b = new QPushButton(t); QObject::connect(b, &QPushButton::clicked, w, [f] { if (f) f(); }); fb->addWidget(b); };
    file(Text::tr("New…"), files.create); file(Text::tr("Open…"), files.open); file(Text::tr("Close"), files.close); file(Text::tr("Save"), files.save); file(Text::tr("Save as…"), files.saveAs); file(Text::tr("Save copy"), files.saveCopy);
    fb->addSpacing(8);
    file(Text::tr("Machine (MDD)…"), files.machine);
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
    top->addTab(prefs, Text::tr("Machining preferences"));
    all->addWidget(top);

    auto* bottom = new QTabWidget;
    auto* space = new QWidget;
    auto* grid = new QGridLayout(space);
    auto* picture = new StockPicture;
    grid->addWidget(picture, 0, 0, 1, 2);
    auto* dia = number(s.stockDiameter, 0.1), *bore = number(s.stockBore, 0), *face = number(s.faceAllowance, 0), *back = number(s.backAllowance, 0), *len = number(s.partLength, 0.1);
    auto* sf = new QFormLayout;
    sf->addRow(Text::tr("Stock diameter"), dia);
    sf->addRow(Text::tr("Stock hole diameter"), bore);
    sf->addRow(Text::tr("Stock in front of Z0 (Z+)"), face);
    sf->addRow(Text::tr("Part length"), len);
    sf->addRow(Text::tr("Stock behind the part"), back);
    grid->addLayout(sf, 1, 0);
    auto* cf = new QFormLayout;
    auto* diameters = new QComboBox;
    diameters->addItems({Text::tr("Diameter"), Text::tr("Radius")});
    diameters->setCurrentIndex(s.diameters ? 0 : 1);
    auto* clearance = number(s.clearance, 0.1, 100);
    cf->addRow(Text::tr("Show X as"), diameters);
    cf->addRow(Text::tr("Clearance for new processes"), clearance);
    auto* note = new QLabel(Text::tr("Z0 is the finished front face, and the part lies in negative Z. Rapid moves start outside the stock that is left at that moment."));
    note->setWordWrap(true);
    cf->addRow(note);
    grid->addLayout(cf, 1, 1);
    bottom->addTab(space, Text::tr("Workspace"));
    all->addWidget(bottom);
    const auto read = [=] {
        Setup n = s;
        if (!name->text().trimmed().isEmpty()) n.name = name->text().trimmed();
        n.programNumber = prog->value(); n.stockDiameter = dia->value(); n.stockBore = std::min(bore->value(), dia->value() - 0.1); n.faceAllowance = face->value();
        n.backAllowance = back->value(); n.partLength = len->value(); n.post = post->currentText(); n.comment = comment->toPlainText(); n.material = material->currentIndex();
        n.diameters = diameters->currentIndex() == 0; n.clearance = clearance->value(); n.tolerance = tolerance->value();
        return n;
    };
    picture->value = read;
    for (auto* b : {dia, bore, face, back, len}) QObject::connect(b, &QDoubleSpinBox::valueChanged, picture, [picture] { picture->update(); });
    return {w, read};
}

Sheet<Tool> toolEditor(const Tool& t) {
    auto* w = new QWidget;
    auto* all = new QHBoxLayout(w);
    all->setContentsMargins(0, 0, 0, 0);
    auto* left = new QVBoxLayout;
    all->addLayout(left);
    // Tool type and insert shape as buttons, the way a tool drawer is laid out.
    auto* kinds = new QButtonGroup(w);
    auto* matrix = new QGridLayout;
    matrix->setSpacing(2);
    for (int i = 0; i < 7; ++i) {
        Tool sample;
        sample.kind = static_cast<ToolKind>(i);
        if (sample.kind == ToolKind::Inside) { sample.tipAngle = 55; sample.leadAngle = 93; }
        if (sample.kind == ToolKind::Thread || sample.kind == ToolKind::ThreadInside) { sample.tipAngle = 60; sample.leadAngle = 60; }
        auto* b = new QToolButton;
        b->setIcon(toolIcon(sample));
        b->setIconSize({34, 34});
        b->setCheckable(true);
        b->setToolTip(toolKindName(sample.kind));
        b->setText(toolKindName(sample.kind));
        kinds->addButton(b, i);
        matrix->addWidget(b, i / 4, i % 4);
    }
    kinds->button(static_cast<int>(t.kind))->setChecked(true);
    auto* kindBox = new QGroupBox(Text::tr("Tool type"));
    kindBox->setLayout(matrix);
    left->addWidget(kindBox);
    const QString deg = QStringLiteral("°");
    auto* nose = number(t.noseRadius, 0, 50), *tip = number(t.tipAngle, 1, 170, deg), *lead = number(t.leadAngle, 1, 170, deg), *edge = number(t.edgeLength, 0.1, 1000);
    auto* width = number(t.width, 0.1, 100), *dia = number(t.diameter, 0.1, 500), *point = number(t.pointAngle, 11, 179, deg), *b = number(t.bAxis, -30, 210, deg);
    auto* inserts = new QGroupBox(Text::tr("Insert"));
    auto* ig = new QGridLayout(inserts);
    ig->setSpacing(2);
    int col = 0;
    for (const auto& [letter, angle] : {std::pair{"C", 80.0}, {"D", 55.0}, {"V", 35.0}, {"T", 60.0}, {"W", 80.0}, {"S", 90.0}, {"K", 55.0}, {"E", 75.0}}) {
        auto* k = new QToolButton;
        k->setText(QString(letter) + "\n" + num(angle) + deg);
        k->setMinimumWidth(38);
        QObject::connect(k, &QToolButton::clicked, w, [tip, angle] { tip->setValue(angle); });
        ig->addWidget(k, col / 4, col % 4);
        ++col;
    }
    left->addWidget(inserts);
    auto* preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumSize(130, 130);
    preview->setStyleSheet("background:#e9eef3;border:1px solid #9fb0bf");
    left->addWidget(preview, 1);
    auto* form = new QFormLayout;
    all->addLayout(form);
    auto* num_ = integer(t.number, 1, 999), *suffix = integer(t.suffix, 1, 99);
    auto* name = new QLineEdit(QString::fromStdString(t.name)), *holder = new QLineEdit(QString::fromStdString(t.holder)), *material = new QLineEdit(QString::fromStdString(t.material)), *comment = new QLineEdit(QString::fromStdString(t.comment));
    auto* rot = new QComboBox;
    rot->addItems({Text::tr("Forward (M203 / M303)"), Text::tr("Reverse (M204 / M304)")});
    rot->setCurrentIndex(static_cast<int>(t.rotation));
    auto* problem = new QLabel;
    problem->setStyleSheet("color:#b3261e");
    problem->setWordWrap(true);
    form->addRow(Text::tr("Tool number and ID suffix"), rowWidget({num_, suffix}));
    form->addRow(Text::tr("Name"), name);
    form->addRow(Text::tr("Nose radius"), nose);
    form->addRow(Text::tr("Insert angle"), tip);
    form->addRow(Text::tr("Lead angle"), lead);
    form->addRow(Text::tr("Cutting edge length / reach"), edge);
    form->addRow(Text::tr("Width"), width);
    form->addRow(Text::tr("Diameter"), dia);
    form->addRow(Text::tr("Point angle"), point);
    auto* angles = new QWidget;
    auto* al = new QHBoxLayout(angles);
    al->setContentsMargins(0, 0, 0, 0);
    al->addWidget(b, 1);
    for (const int a : {0, 45, 90}) { auto* k = new QToolButton; k->setText(QString::number(a) + deg); QObject::connect(k, &QToolButton::clicked, w, [b, a] { b->setValue(a); }); al->addWidget(k); }
    form->addRow(Text::tr("B axis, main spindle"), angles);
    form->addRow(Text::tr("Spindle direction"), rot);
    form->addRow(Text::tr("Holder"), holder);
    form->addRow(Text::tr("Tool material"), material);
    form->addRow(Text::tr("Comment"), comment);
    form->addRow(problem);
    const auto read = [=] {
        Tool n = t;
        n.number = num_->value(); n.suffix = suffix->value(); n.name = name->text().toStdString(); n.kind = static_cast<ToolKind>(kinds->checkedId());
        n.noseRadius = nose->value(); n.tipAngle = tip->value(); n.leadAngle = lead->value(); n.edgeLength = edge->value(); n.width = width->value();
        n.diameter = dia->value(); n.pointAngle = point->value(); n.bAxis = b->value(); n.rotation = static_cast<Rotation>(rot->currentIndex());
        n.holder = holder->text().toStdString(); n.material = material->text().toStdString(); n.comment = comment->text().toStdString();
        return n;
    };
    const auto update = [=] {
        const Tool n = read();
        const bool drill = n.kind == ToolKind::Drill;
        inserts->setEnabled(!drill && !n.groove());
        form->setRowVisible(nose, !drill);
        form->setRowVisible(tip, !drill && !n.groove());
        form->setRowVisible(lead, !drill && !n.groove());
        form->setRowVisible(width, n.groove());
        form->setRowVisible(dia, drill);
        form->setRowVisible(point, drill);
        const std::string p = n.problem();
        problem->setText(p.empty() ? QString() : coreText(p));
        if (p.empty()) preview->setPixmap(toolIcon(n).pixmap(120, 120));
    };
    for (auto* s : {nose, tip, lead, edge, width, dia, point}) QObject::connect(s, &QDoubleSpinBox::valueChanged, w, update);
    QObject::connect(kinds, &QButtonGroup::idClicked, w, update);
    update();
    return {w, read, [read] { const std::string p = read().problem(); return p.empty() ? QString() : coreText(p); }};
}

Sheet<Operation> operationEditor(const Operation& op, const std::vector<Tool>& tools, const Machine& machine, int material, const PickLimits& pick) {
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

    const bool shaped = op.process == Process::Rough || op.process == Process::Contour || op.process == Process::Groove;
    auto* g1 = group(Text::tr("Process"));
    auto* tool = new QComboBox;
    for (const Tool& t : tools) tool->addItem(toolIcon(t), QStringLiteral("T%1.%2  %3").arg(t.number).arg(t.suffix, 2, 10, QLatin1Char('0')).arg(QString::fromStdString(t.name)));
    tool->setCurrentIndex(op.toolId);
    auto* approach = new QComboBox;
    for (int i = 0; i < 3; ++i) approach->addItem(approachName(static_cast<Approach>(i)));
    approach->setCurrentIndex(static_cast<int>(op.approach));
    g1->addRow(Text::tr("Tool"), tool);
    g1->addRow(Text::tr("Spindle"), side);
    if (shaped) g1->addRow(Text::tr("Approach type"), approach);
    g1->addRow(Text::tr("Comment"), comment);
    auto* depth = number(op.depthOfCut, 0.01, 100), *stock = number(op.finishStock, 0, 50), *xs = number(op.xStock * 2, 0, 50), *zs = number(op.zStock, 0, 50);
    auto* clr = number(op.clearance, 0.1, 100), *pull = number(op.pullOff, 0, 20), *peck = number(op.peck, 0, 500), *hole = number(op.depth, 0.1, 5000), *cut = number(op.cutOffX * 2, -10, 5000);
    auto* finish = check(Text::tr("Finish pass along the shape"), op.finishPass), *under = check(Text::tr("Rough undercuts"), op.undercuts);
    if (op.process == Process::Rough) { g1->addRow(Text::tr("Depth of cut (radius)"), depth); g1->addRow(Text::tr("Pull off"), pull); }
    if (shaped) { g1->addRow(Text::tr("Finish stock"), stock); g1->addRow(Text::tr("X stock (diameter)"), xs); g1->addRow(Text::tr("Z stock"), zs); }
    if (op.process == Process::Drill) g1->addRow(Text::tr("Depth, full diameter"), hole);
    if (op.process == Process::Drill || op.process == Process::CutOff || op.process == Process::Groove) g1->addRow(Text::tr("Peck (0 = none)"), peck);
    if (op.process == Process::CutOff) g1->addRow(Text::tr("End diameter"), cut);
    g1->addRow(Text::tr("Clearance"), clr);
    if (op.process == Process::Rough || op.process == Process::Groove) g1->addRow(finish);
    if (op.process == Process::Rough) g1->addRow(under);

    auto* major = number(op.threadDiameter, 0.1), *pitch = number(op.pitch, 0.05, 100), *tdepth = number(op.threadDepth, 0.01, 50), *first = number(op.firstCut, 0.01, 20), *allow = number(op.threadAllowance, 0, 5);
    auto* spring = integer(op.springPasses, 1, 20);
    auto* cycle = check(Text::tr("Use the thread cycle of the machine"), op.threadCycle);
    if (op.process == Process::Thread) {
        auto* t = group(Text::tr("Thread"));
        t->addRow(Text::tr("Diameter (outside: major, inside: hole)"), major);
        t->addRow(Text::tr("Pitch"), pitch);
        t->addRow(Text::tr("Thread depth (radius)"), tdepth);
        t->addRow(Text::tr("First cut (radius)"), first);
        t->addRow(Text::tr("Finishing allowance (radius)"), allow);
        t->addRow(Text::tr("Finishing passes"), spring);
        t->addRow(cycle);
        QObject::connect(pitch, &QDoubleSpinBox::valueChanged, w, [=](double p) { tdepth->setValue(p * (tools[static_cast<std::size_t>(std::max(0, tool->currentIndex()))].inside() ? 0.5413 : 0.6134)); });
    }

    auto* g2 = group(Text::tr("Machining markers"));
    const Limit z0(op.limits.zStart, 1), z1(op.limits.zEnd, 1), x0(op.limits.xMin, 2), x1(op.limits.xMax, 2);
    if (op.process != Process::CutOff) g2->addRow(Text::tr("Start Z"), z0.widget());
    if (op.process != Process::Drill) g2->addRow(op.process == Process::CutOff ? Text::tr("Finished face Z") : Text::tr("End Z"), z1.widget());
    if (shaped) { g2->addRow(Text::tr("Smallest diameter"), x0.widget()); g2->addRow(Text::tr("Largest diameter"), x1.widget()); }
    auto* fromModel = new QPushButton(Text::tr("Use the selection in the model"));
    g2->addRow(fromModel);
    auto* hint = new QLabel(Text::tr("Unticked limits follow the markers on the selected shape. On the second spindle, Z0 is the finished back face."));
    hint->setWordWrap(true);
    g2->addRow(hint);
    QObject::connect(fromModel, &QPushButton::clicked, w, [=] {
        const auto b = pick(static_cast<Side>(side->currentIndex()));
        if (!b) { hint->setText(Text::tr("Select faces, edges or geometry in the model first.")); return; }
        z0.set(b->zMax);
        z1.set(b->zMin);
        if (shaped && b->xMax - b->xMin > 1e-6) { x0.set(b->xMin); x1.set(b->xMax); }
    });

    auto* g3 = group(Text::tr("Speed and feed"));
    auto* css = check(Text::tr("Constant surface speed (G96)"), op.css);
    auto* speed = number(op.cuttingSpeed, 1, 3000, " m/min", 0), *rpm = number(op.rpm, 1, 20000, Text::tr(" rpm"), 0), *maxRpm = number(op.maxRpm, 1, 20000, Text::tr(" rpm"), 0), *feed = number(op.feed, 0.001, 50, Text::tr(" mm/rev"));
    if (op.process == Process::Thread || op.process == Process::Drill) css->setChecked(false);
    if (op.process != Process::Thread && op.process != Process::Drill) g3->addRow(css);
    g3->addRow(Text::tr("Cutting speed"), speed);
    g3->addRow(Text::tr("Largest spindle speed"), maxRpm);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    if (op.process != Process::Thread) g3->addRow(Text::tr("Feed"), feed);
    struct Row { std::string id; QCheckBox* on; QComboBox* level; };
    std::vector<Row> coolants;
    auto* g4 = group(Text::tr("Coolant"));
    for (const CoolantType& t : machine.coolants) {
        const auto use = std::ranges::find(op.coolants, t.id, &CoolantUse::id);
        const bool on = use != op.coolants.end();
        Row r{t.id, check(coreText(t.name) + "  " + QString::fromStdString(t.code), on), nullptr};
        if (t.levels.empty()) g4->addRow(r.on);
        else {
            r.level = new QComboBox;
            r.level->addItem(Text::tr("No pressure code"), QString());
            for (const CoolantLevel& l : t.levels) r.level->addItem(QString::fromStdString(l.name + "  " + l.code), QString::fromStdString(l.name));
            r.level->setCurrentIndex(std::max(0, r.level->findData(QString::fromStdString(on ? use->level : t.standardLevel))));
            r.level->setEnabled(on);
            QObject::connect(r.on, &QCheckBox::toggled, r.level, &QWidget::setEnabled);
            g4->addRow(r.on, r.level);
        }
        r.on->setObjectName("coolant_" + QString::fromStdString(t.id));
        if (r.level) r.level->setObjectName("pressure_" + QString::fromStdString(t.id));
        coolants.push_back(r);
    }
    auto* fromMaterial = new QPushButton(Text::tr("Suggest for %1").arg(materials()[static_cast<std::size_t>(std::clamp(material, 0, 9))].name));
    g3->addRow(fromMaterial);
    QObject::connect(fromMaterial, &QPushButton::clicked, w, [=] {
        Operation n = op;
        suggest(n, material);
        speed->setValue(n.cuttingSpeed);
        feed->setValue(n.feed);
        const Tool& t = tools[static_cast<std::size_t>(std::max(0, tool->currentIndex()))];
        const double d = op.process == Process::Thread ? major->value() : t.kind == ToolKind::Drill ? t.diameter : 0;
        if (d > 0) rpm->setValue(std::min(4000.0, n.cuttingSpeed * 1000 / (std::numbers::pi * d)));
    });
    const auto speeds = [=] {
        g3->setRowVisible(speed, css->isChecked());
        g3->setRowVisible(maxRpm, css->isChecked());
        g3->setRowVisible(rpm, !css->isChecked());
    };
    QObject::connect(css, &QCheckBox::toggled, w, speeds);
    speeds();
    const auto read = [=] {
        Operation n = op;
        n.comment = comment->text().toStdString();
        n.toolId = tool->currentIndex();
        n.side = static_cast<Side>(side->currentIndex());
        n.approach = static_cast<Approach>(approach->currentIndex());
        n.limits = {z0.value(), z1.value(), x0.value(), x1.value()};
        n.depthOfCut = depth->value(); n.finishStock = stock->value(); n.xStock = xs->value() / 2; n.zStock = zs->value();
        n.clearance = clr->value(); n.pullOff = pull->value(); n.peck = peck->value(); n.depth = hole->value(); n.cutOffX = cut->value() / 2;
        n.finishPass = finish->isChecked(); n.undercuts = under->isChecked(); n.css = css->isChecked(); n.cuttingSpeed = speed->value();
        n.rpm = rpm->value(); n.maxRpm = maxRpm->value(); n.feed = feed->value();
        n.coolants.clear();
        for (const Row& r : coolants) if (r.on->isChecked()) n.coolants.push_back({r.id, r.level ? r.level->currentData().toString().toStdString() : std::string()});
        n.threadDiameter = major->value(); n.pitch = pitch->value(); n.threadDepth = tdepth->value(); n.firstCut = first->value();
        n.threadAllowance = allow->value(); n.springPasses = spring->value(); n.threadCycle = cycle->isChecked();
        return n;
    };
    left->addStretch(1);
    right->addStretch(1);
    return {w, read};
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
Sheet<Machine> machineEditor(const Machine& m) {
    auto* w = new QWidget;
    auto* all = new QVBoxLayout(w);
    all->setContentsMargins(0, 0, 0, 0);
    auto* form = new QFormLayout;
    all->addLayout(form);
    auto* name = new QLineEdit(QString::fromStdString(m.name));
    auto* off = new QLineEdit(QString::fromStdString(m.coolantOff));
    form->addRow(Text::tr("Machine"), name);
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
        Machine n{name->text().trimmed().toStdString(), off->text().trimmed().toUpper().toStdString(), {}};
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

bool editPlane(QWidget* parent, cad::Plane& p) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Coordinate system"));
    auto* form = new QFormLayout(&d);
    auto* name = new QLineEdit(QString::fromStdString(p.name));
    auto* preset = new QComboBox;
    preset->addItems({Text::tr("Keep the directions"), Text::tr("ZX, lathe plane"), Text::tr("XY, end face"), Text::tr("ZY, from the side")});
    const QString deg = QStringLiteral("°");
    auto* x = number(p.origin.X()), *y = number(p.origin.Y()), *z = number(p.origin.Z());
    auto* rh = number(0, -360, 360, deg), *rv = number(0, -360, 360, deg), *rd = number(0, -360, 360, deg), *off = number(0);
    form->addRow(Text::tr("Name"), name);
    form->addRow(Text::tr("Directions"), preset);
    form->addRow(Text::tr("Origin X (radius)"), x);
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
    p.origin = gp_Pnt(x->value(), y->value(), z->value());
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
    form->addRow(Text::tr("Language"), lang);
    form->addRow(Text::tr("Interface"), level);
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
    s.setValue("sendFolder", send->text());
    s.setValue("editor", editor->currentData());
    s.setValue("chiphappens", chip->text());
    s.setValue("customEditor", custom->text());
    return true;
}
