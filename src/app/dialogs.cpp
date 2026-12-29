#include "dialogs.hpp"
#include "editor.hpp"
#include "icons.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QVBoxLayout>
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

bool editSetup(QWidget* parent, Setup& s, const QStringList& posts) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Document control"));
    auto* form = new QFormLayout(&d);
    auto* name = new QLineEdit(s.name);
    auto* prog = integer(s.programNumber, 1, 99999999);
    auto* dia = number(s.stockDiameter, 0.1), *bore = number(s.stockBore, 0), *face = number(s.faceAllowance, 0), *back = number(s.backAllowance, 0), *len = number(s.partLength, 0.1);
    auto* post = new QComboBox;
    post->addItems(posts);
    post->setCurrentText(s.post);
    form->addRow(Text::tr("Part name"), name);
    form->addRow(Text::tr("Program number"), prog);
    form->addRow(Text::tr("Machine / post processor"), post);
    form->addRow(Text::tr("Stock diameter"), dia);
    form->addRow(Text::tr("Stock hole diameter"), bore);
    form->addRow(Text::tr("Part length"), len);
    form->addRow(Text::tr("Allowance on the front face"), face);
    form->addRow(Text::tr("Stock behind the part"), back);
    auto* note = new QLabel(Text::tr("Z0 is the finished front face, and the part lies in negative Z. X values are diameters."));
    note->setWordWrap(true);
    form->addRow(note);
    form->addRow(buttons(&d));
    if (d.exec() != QDialog::Accepted) return false;
    s = {name->text().trimmed().isEmpty() ? s.name : name->text().trimmed(), prog->value(), dia->value(), std::min(bore->value(), dia->value() - 0.1),
         face->value(), back->value(), len->value(), post->currentText()};
    return true;
}

bool editTool(QWidget* parent, Tool& t) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Tool"));
    auto* form = new QFormLayout(&d);
    auto* num = integer(t.number, 1, 999), *suffix = integer(t.suffix, 1, 99);
    auto* name = new QLineEdit(QString::fromStdString(t.name));
    auto* kind = new QComboBox;
    for (int i = 0; i < 7; ++i) kind->addItem(toolKindName(static_cast<ToolKind>(i)));
    kind->setCurrentIndex(static_cast<int>(t.kind));
    const QString deg = QStringLiteral("°");
    auto* nose = number(t.noseRadius, 0, 50), *tip = number(t.tipAngle, 1, 170, deg), *lead = number(t.leadAngle, 1, 170, deg), *edge = number(t.edgeLength, 0.1, 1000);
    auto* width = number(t.width, 0.1, 100), *dia = number(t.diameter, 0.1, 500), *point = number(t.pointAngle, 11, 179, deg), *b = number(t.bAxis, -30, 210, deg);
    auto* rot = new QComboBox;
    rot->addItems({Text::tr("Forward (M203 / M303)"), Text::tr("Reverse (M204 / M304)")});
    rot->setCurrentIndex(static_cast<int>(t.rotation));
    auto* preview = new QLabel;
    preview->setAlignment(Qt::AlignCenter);
    auto* problem = new QLabel;
    problem->setStyleSheet("color:#b3261e");
    form->addRow(preview);
    form->addRow(Text::tr("Tool number and ID suffix"), rowWidget({num, suffix}));
    form->addRow(Text::tr("Name"), name);
    form->addRow(Text::tr("Type"), kind);
    form->addRow(Text::tr("Nose radius"), nose);
    form->addRow(Text::tr("Insert angle"), tip);
    form->addRow(Text::tr("Lead angle"), lead);
    form->addRow(Text::tr("Cutting edge length / reach"), edge);
    form->addRow(Text::tr("Width"), width);
    form->addRow(Text::tr("Diameter"), dia);
    form->addRow(Text::tr("Point angle"), point);
    form->addRow(Text::tr("B axis, main spindle"), b);
    form->addRow(Text::tr("Spindle direction"), rot);
    form->addRow(problem);
    auto* box = buttons(&d);
    form->addRow(box);
    const auto read = [&] {
        Tool n;
        n.number = num->value(); n.suffix = suffix->value(); n.name = name->text().toStdString(); n.kind = static_cast<ToolKind>(kind->currentIndex());
        n.noseRadius = nose->value(); n.tipAngle = tip->value(); n.leadAngle = lead->value(); n.edgeLength = edge->value(); n.width = width->value();
        n.diameter = dia->value(); n.pointAngle = point->value(); n.bAxis = b->value(); n.rotation = static_cast<Rotation>(rot->currentIndex());
        return n;
    };
    const auto update = [&] {
        const Tool n = read();
        const bool drill = n.kind == ToolKind::Drill;
        form->setRowVisible(nose, !drill);
        form->setRowVisible(tip, !drill && !n.groove());
        form->setRowVisible(lead, !drill && !n.groove());
        form->setRowVisible(width, n.groove());
        form->setRowVisible(dia, drill);
        form->setRowVisible(point, drill);
        const std::string p = n.problem();
        problem->setText(p.empty() ? QString() : coreText(p));
        box->button(QDialogButtonBox::Ok)->setEnabled(p.empty());
        if (p.empty()) preview->setPixmap(toolIcon(n).pixmap(96, 96));
    };
    for (auto* s : {nose, tip, lead, edge, width, dia, point}) QObject::connect(s, &QDoubleSpinBox::valueChanged, &d, update);
    QObject::connect(kind, &QComboBox::currentIndexChanged, &d, update);
    update();
    if (d.exec() != QDialog::Accepted) return false;
    t = read();
    return true;
}

bool editOperation(QWidget* parent, Operation& op, const std::vector<Tool>& tools, const PickLimits& pick) {
    QDialog d(parent);
    d.setWindowTitle(Text::tr("Process: %1").arg(processName(op.process)));
    auto* outer = new QVBoxLayout(&d);
    auto* columns = new QHBoxLayout;
    outer->addLayout(columns);
    const auto group = [&](const QString& title) { auto* g = new QGroupBox(title); auto* f = new QFormLayout(g); columns->addWidget(g); return f; };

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
        outer->addWidget(buttons(&d, Text::tr("Do it")));
        if (d.exec() != QDialog::Accepted) return false;
        op.comment = comment->text().toStdString();
        op.code = code->toPlainText().toStdString();
        return true;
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
        QObject::connect(pitch, &QDoubleSpinBox::valueChanged, &d, [&](double p) { tdepth->setValue(p * (tools[static_cast<std::size_t>(std::max(0, tool->currentIndex()))].inside() ? 0.5413 : 0.6134)); });
    }

    auto* g2 = group(Text::tr("Machining markers"));
    const Limit z0(op.limits.zStart, 1), z1(op.limits.zEnd, 1), x0(op.limits.xMin, 2), x1(op.limits.xMax, 2);
    if (op.process != Process::CutOff) g2->addRow(Text::tr("Start Z"), z0.widget());
    if (op.process != Process::Drill) g2->addRow(op.process == Process::CutOff ? Text::tr("Finished face Z") : Text::tr("End Z"), z1.widget());
    if (shaped) { g2->addRow(Text::tr("Smallest diameter"), x0.widget()); g2->addRow(Text::tr("Largest diameter"), x1.widget()); }
    auto* fromModel = new QPushButton(Text::tr("Use the selection in the model"));
    g2->addRow(fromModel);
    auto* hint = new QLabel(Text::tr("Unticked limits are found automatically. On the second spindle, Z0 is the finished back face."));
    hint->setWordWrap(true);
    g2->addRow(hint);
    QObject::connect(fromModel, &QPushButton::clicked, &d, [&] {
        const auto b = pick(static_cast<Side>(side->currentIndex()));
        if (!b) { hint->setText(Text::tr("Select faces, edges or geometry in the model first.")); return; }
        z0.set(b->zMax);
        z1.set(b->zMin);
        if (shaped && b->xMax - b->xMin > 1e-6) { x0.set(b->xMin); x1.set(b->xMax); }
    });

    auto* g3 = group(Text::tr("Speed and feed"));
    auto* css = check(Text::tr("Constant surface speed (G96)"), op.css);
    auto* speed = number(op.cuttingSpeed, 1, 3000, " m/min", 0), *rpm = number(op.rpm, 1, 20000, Text::tr(" rpm"), 0), *maxRpm = number(op.maxRpm, 1, 20000, Text::tr(" rpm"), 0), *feed = number(op.feed, 0.001, 50, Text::tr(" mm/rev"));
    auto* coolant = check(Text::tr("Coolant"), op.coolant);
    if (op.process == Process::Thread || op.process == Process::Drill) css->setChecked(false);
    if (op.process != Process::Thread && op.process != Process::Drill) g3->addRow(css);
    g3->addRow(Text::tr("Cutting speed"), speed);
    g3->addRow(Text::tr("Largest spindle speed"), maxRpm);
    g3->addRow(Text::tr("Spindle speed"), rpm);
    if (op.process != Process::Thread) g3->addRow(Text::tr("Feed"), feed);
    g3->addRow(coolant);
    const auto speeds = [&] {
        g3->setRowVisible(speed, css->isChecked());
        g3->setRowVisible(maxRpm, css->isChecked());
        g3->setRowVisible(rpm, !css->isChecked());
    };
    QObject::connect(css, &QCheckBox::toggled, &d, speeds);
    speeds();
    outer->addWidget(buttons(&d, Text::tr("Do it")));
    if (d.exec() != QDialog::Accepted) return false;

    op.comment = comment->text().toStdString();
    op.toolId = tool->currentIndex();
    op.side = static_cast<Side>(side->currentIndex());
    op.approach = static_cast<Approach>(approach->currentIndex());
    op.limits = {z0.value(), z1.value(), x0.value(), x1.value()};
    op.depthOfCut = depth->value(); op.finishStock = stock->value(); op.xStock = xs->value() / 2; op.zStock = zs->value();
    op.clearance = clr->value(); op.pullOff = pull->value(); op.peck = peck->value(); op.depth = hole->value(); op.cutOffX = cut->value() / 2;
    op.finishPass = finish->isChecked(); op.undercuts = under->isChecked(); op.css = css->isChecked(); op.cuttingSpeed = speed->value();
    op.rpm = rpm->value(); op.maxRpm = maxRpm->value(); op.feed = feed->value(); op.coolant = coolant->isChecked();
    op.threadDiameter = major->value(); op.pitch = pitch->value(); op.threadDepth = tdepth->value(); op.firstCut = first->value();
    op.threadAllowance = allow->value(); op.springPasses = spring->value(); op.threadCycle = cycle->isChecked();
    return true;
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
    form->addRow(Text::tr("Language"), lang);
    form->addRow(Text::tr("Open posted programs in"), editor);
    auto* chipRow = rowWidget({browse(chip), chip});
    auto* customRow = rowWidget({browse(custom), custom});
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
    s.setValue("editor", editor->currentData());
    s.setValue("chiphappens", chip->text());
    s.setValue("customEditor", custom->text());
    return true;
}
