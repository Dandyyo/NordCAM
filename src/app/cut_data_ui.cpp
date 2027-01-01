// Cutting data that are kept in a tool: what the buttons in the processes say, and the window where they are changed.
#include "dialogs.hpp"
#include "core/catalog.hpp"
#include "core/milling.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>
#include <numbers>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };
QString materialName(int m) { return m < 0 ? Text::tr("All materials") : materials()[static_cast<std::size_t>(std::clamp(m, 0, 9))].name; }
QString perText(const Tool& t) { return t.milling() ? Text::tr(" mm/tooth") : Text::tr(" mm/rev"); }
// A number with the unit that the field for it would show.
QString shown(double v, const QString& unit, int decimals, bool in) {
    const std::unique_ptr<QDoubleSpinBox> b(unitBox(unit, decimals));
    b->setRange(0, 1e6);
    if (auto* l = dynamic_cast<LengthBox*>(b.get())) l->setInch(in);
    b->setValue(v);
    return b->text();
}
QDoubleSpinBox* number(const char* name, double most, const QString& unit, int decimals) {
    auto* b = unitBox(unit, decimals);
    b->setObjectName(name);
    b->setRange(0, most);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    return b;
}
double threadOrDrill(const Operation& op, const Tool& t) { // the diameter that the speed of the spindle is worked out from; 0 = it follows the cut
    return op.process == Process::Thread ? op.threadDiameter : t.kind != ToolKind::Drill ? 0 : t.centre.empty() ? t.diameter : centreMouthOf(t);
}
} // namespace

double drillSpeedDiameter(const Tool& t) { return std::max(0.5, t.centre.empty() ? t.diameter : t.centreMouth(t.centreDepth(1e9) / 2)); }

void useToolData(Operation& op, const Tool& tool, int material) {
    const CutData* own = tool.dataFor(material, static_cast<int>(op.process));
    if (!own) return;
    op.cuttingSpeed = own->speed;
    if (own->feed > 0 && op.process != Process::Thread) op.feed = own->feed;
    if (const double d = threadOrDrill(op, tool); d > 0) op.rpm = clearRpm(op.cuttingSpeed, d);
}
std::expected<CutData, QString> usedData(const Operation& op, const Tool& tool, int material) {
    CutData d;
    d.material = std::clamp(material, 0, 9);
    d.process = static_cast<int>(op.process);
    const auto speed = [](double rpm, double diameter) { return rpm * std::numbers::pi * diameter / 1000; };
    if (mills(op.process)) {
        d.speed = speed(op.rpm, tool.milling() ? tool.largest() : threadOrDrill(op, tool)); // as in the main spindle
        d.feed = tool.milling() && tool.mill.form == MillForm::Tap ? 0 : op.mill.feed / std::max(1.0, op.rpm) / (tool.milling() ? std::max(1, tool.mill.teeth) : 1);
        if (op.process == Process::MillRough || op.process == Process::MillDynamic) { d.depth = op.depthOfCut; d.side = op.mill.sideStep; }
        if (op.process == Process::MillContour && op.mill.chamfer <= 0) d.depth = op.depthOfCut > 0 ? std::min(op.depthOfCut, op.depth) : op.depth;
        return d;
    }
    const double across = threadOrDrill(op, tool);
    if (!op.css && across <= 0) return std::unexpected(Text::tr("The spindle turns with the same speed at every diameter here, so there is no cutting speed to keep. Tick constant cutting speed first."));
    d.speed = op.css ? op.cuttingSpeed : speed(op.rpm, across);
    d.feed = op.process == Process::Thread ? 0 : op.feed;
    if (op.process == Process::Rough) d.depth = op.depthOfCut;
    return d;
}

QString dataText(const CutData& d, const Tool& t) {
    QStringList out{shown(d.speed, " m/min", 0, inches())};
    if (d.feed > 0) out << shown(d.feed, perText(t), t.milling() ? 4 : 3, inches());
    if (d.depth > 0) out << Text::tr("%1 deep").arg(lenUnit(d.depth));
    if (d.side > 0) out << Text::tr("%1 sideways").arg(lenUnit(d.side));
    return out.join(", ");
}
QString dataOffer(const Tool& t, int material, Process p) {
    return t.dataFor(material, static_cast<int>(p)) || (t.milling() && t.mill.speed > 0) ? Text::tr("Use the numbers in the tool") : Text::tr("Suggest for %1").arg(materialName(std::max(0, material)));
}
QString dataSource(const Tool& t, int material, Process p) {
    if (const CutData* d = t.dataFor(material, static_cast<int>(p))) {
        QString out = materialName(d->material) + ": " + dataText(*d, t) + ". " + (d->tried ? Text::tr("Tried on the machine.") : Text::tr("Not tried on the machine yet."));
        if (!d->note.empty()) out += "\n" + QString::fromStdString(d->note);
        return out;
    }
    if (t.milling() && t.mill.speed > 0) return Text::tr("The tool has one cutting speed and feed for all materials. Numbers for %1 alone can be kept beside them.").arg(materialName(std::max(0, material)));
    return Text::tr("A cautious estimate for the material. It is not from the maker of the tool, and it is not tried.");
}
QWidget* dataButtons(QPushButton* fill, const ToolData& data) {
    auto* keep = new QPushButton(Text::tr("Keep…"));
    keep->setObjectName("keepData");
    keep->setToolTip(Text::tr("Keeps the speed and the feed in the tool for this material, for the next time."));
    if (data.keep) QObject::connect(keep, &QPushButton::clicked, keep, data.keep, Qt::QueuedConnection); else keep->setEnabled(false);
    fill->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed); // a long name of a material does not make the form wider
    auto* w = new QWidget;
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->addWidget(fill, 1);
    l->addWidget(keep);
    return w;
}

std::optional<std::vector<CutData>> editData(QWidget* parent, const Tool& t, int material, double millRpm) {
    QDialog d(parent);
    d.setObjectName("cutData");
    d.setWindowTitle(Text::tr("Cutting data in T%1  %2").arg(t.number).arg(QString::fromStdString(t.name)));
    auto* all = new QVBoxLayout(&d);
    const QString what = Text::tr("Suggestions in the processes come from the row that fits the material and the process best. Without one, they are a cautious estimate. Nothing that is made already is changed.");
    auto* about = new QLabel(what);
    about->setWordWrap(true);
    setLook(about, "note");
    all->addWidget(about);
    auto* table = new QTableWidget(0, 7);
    table->setObjectName("cutDataRows");
    table->setHorizontalHeaderLabels({Text::tr("Material"), Text::tr("Process"), Text::tr("Cutting speed"), Text::tr("Feed"), Text::tr("Cut"), Text::tr("Tried"), Text::tr("Note")});
    table->verticalHeader()->hide();
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setMinimumSize(680, 180);
    all->addWidget(table, 1);
    auto* line = new QHBoxLayout;
    auto* add = new QPushButton(Text::tr("Add")), *remove = new QPushButton(Text::tr("Remove"));
    add->setObjectName("addData");
    remove->setObjectName("removeData");
    line->addWidget(add);
    line->addWidget(remove);
    line->addStretch(1);
    all->addLayout(line);
    auto* row = new QWidget;
    auto* f = new QFormLayout(row);
    f->setContentsMargins(0, 0, 0, 0);
    auto *of = new QComboBox, *use = new QComboBox;
    of->setObjectName("dataMaterial");
    use->setObjectName("dataProcess");
    for (int m = -1; m < static_cast<int>(materials().size()); ++m) of->addItem(materialName(m), m);
    use->addItem(Text::tr("All processes with this tool"), -1);
    for (int p = 0; p < kProcesses; ++p) if (usesTool(static_cast<Process>(p)) && toolFits(static_cast<Process>(p), t)) use->addItem(processIcon(static_cast<Process>(p)), processName(static_cast<Process>(p)), p);
    auto *speed = number("dataSpeed", 3000, " m/min", 1), *feed = number("dataFeed", 20, perText(t), 4), *depth = number("dataDepth", 1000, " mm", 3), *side = number("dataSide", 1000, " mm", 3);
    for (auto* b : {feed, depth, side}) b->setSpecialValueText(Text::tr("Not given"));
    feed->setToolTip(Text::tr("Not given leaves the feed as it is suggested for the material."));
    depth->setToolTip(Text::tr("How deep the cut was, to remember it. It is not put in the process."));
    side->setToolTip(Text::tr("How far the tool went sideways for each cut, to remember it. It is not put in the process."));
    speed->setToolTip(Text::tr("A row without a cutting speed is not used."));
    auto* tried = new QCheckBox(Text::tr("Tried on the machine"));
    tried->setObjectName("dataTried");
    auto* note = new QLineEdit;
    note->setObjectName("dataNote");
    f->addRow(Text::tr("Material"), of);
    f->addRow(Text::tr("Process"), use);
    f->addRow(Text::tr("Cutting speed"), speed);
    f->addRow(t.milling() ? Text::tr("Feed for each tooth") : Text::tr("Feed for each turn"), feed);
    f->addRow(Text::tr("Depth of cut (ap)"), depth);
    f->addRow(Text::tr("Sideways (ae)"), side);
    f->setRowVisible(side, t.milling());
    auto* turns = new QLabel; // what the machine is set to by these numbers
    turns->setObjectName("dataTurns");
    setLook(turns, "dim");
    f->addRow(QString(), turns);
    f->addRow(tried);
    f->addRow(Text::tr("Note"), note);
    all->addWidget(row);
    auto* ok = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    QObject::connect(ok, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    all->addWidget(ok);
    std::vector<CutData> data = t.data;
    const auto now = [&]() -> CutData* { const int r = table->currentRow(); return r >= 0 && r < static_cast<int>(data.size()) ? &data[static_cast<std::size_t>(r)] : nullptr; };
    const auto put = [&](int r) {
        const CutData& k = data[static_cast<std::size_t>(r)];
        const QString unit = t.inch ? " in" : " mm";
        QStringList cut;
        if (k.depth > 0) cut << Text::tr("%1 deep").arg(len(k.depth, t.inch) + unit);
        if (k.side > 0) cut << Text::tr("%1 sideways").arg(len(k.side, t.inch) + unit);
        const QStringList text{materialName(k.material), k.process < 0 ? Text::tr("All") : processName(static_cast<Process>(k.process)), shown(k.speed, " m/min", 0, t.inch), k.feed > 0 ? shown(k.feed, perText(t), 4, t.inch) : QString(),
                               cut.join(" × "), k.tried ? Text::tr("Yes") : QString(), QString::fromStdString(k.note)};
        for (int c = 0; c < text.size(); ++c) table->setItem(r, c, new QTableWidgetItem(text[c]));
    };
    // A tool that turns has one diameter, and for the others an example is shown.
    const auto count = [&] {
        const double across = t.milling() ? t.largest() : t.kind == ToolKind::Drill ? drillSpeedDiameter(t) : t.inch ? 50.8 : 50.0;
        if (speed->value() <= 0 || across <= 0) return turns->setText(QString());
        const double wanted = speed->value() * 1000 / (std::numbers::pi * across), rpm = t.milling() && millRpm > 0 ? std::min(wanted, millRpm) : wanted;
        const double minute = rpm * feed->value() * (t.milling() ? std::max(1, t.mill.teeth) : 1);
        turns->setText((t.onAxis() ? QStringLiteral("⌀%1") : Text::tr("For example on ⌀%1")).arg(len(across, t.inch)) + ": " + num(rpm, 0) + Text::tr(" rpm") + (minute > 0 ? ", " + num(t.inch ? minute / 25.4 : minute, t.inch ? 1 : 0) + (t.inch ? " in/min" : " mm/min") : QString())
                       + (rpm < wanted - 1 ? ". " + Text::tr("Held at the limit of the machine.") : QString()));
    };
    const auto look = [&] { // the row that is chosen, in the fields
        const CutData* k = now();
        row->setEnabled(k);
        remove->setEnabled(k);
        const CutData v = k ? *k : CutData{};
        const QSignalBlocker a(of), b(use), c(speed), e(feed), g(depth), h(side), i(tried), j(note);
        of->setCurrentIndex(std::max(0, of->findData(v.material)));
        if (use->findData(v.process) < 0) use->addItem(processName(static_cast<Process>(v.process)), v.process); // the tool was another one then
        use->setCurrentIndex(use->findData(v.process));
        speed->setValue(v.speed); feed->setValue(v.feed); depth->setValue(v.depth); side->setValue(v.side);
        tried->setChecked(v.tried);
        note->setText(QString::fromStdString(v.note));
        count();
    };
    const auto change = [&](const auto& with) { if (CutData* k = now()) { with(*k); put(table->currentRow()); about->setText(what); } };
    QObject::connect(table, &QTableWidget::currentCellChanged, &d, [&](int r, int, int from, int) { if (r != from) look(); });
    QObject::connect(of, &QComboBox::activated, &d, [&] { change([&](CutData& k) { k.material = of->currentData().toInt(); }); });
    QObject::connect(use, &QComboBox::activated, &d, [&] { change([&](CutData& k) { k.process = use->currentData().toInt(); }); });
    for (const auto& [b, x] : {std::pair{speed, &CutData::speed}, {feed, &CutData::feed}, {depth, &CutData::depth}, {side, &CutData::side}})
        QObject::connect(b, &QDoubleSpinBox::valueChanged, &d, [&change, &count, x](double v) { change([&](CutData& k) { k.*x = v; }); count(); });
    QObject::connect(tried, &QCheckBox::toggled, &d, [&](bool on) { change([&](CutData& k) { k.tried = on; }); });
    QObject::connect(note, &QLineEdit::textEdited, &d, [&](const QString& s) { change([&](CutData& k) { k.note = s.trimmed().toStdString(); }); });
    QObject::connect(add, &QPushButton::clicked, &d, [&] {
        CutData k;
        k.material = std::clamp(material, 0, 9);
        if (t.milling()) { Tool own = t; if (own.mill.speed <= 0) suggestMilling(own, k.material); k.speed = own.mill.speed; k.feed = own.mill.feed; }
        else { Operation o; o.process = t.kind == ToolKind::Drill ? Process::Drill : t.threading() ? Process::Thread : t.groove() ? Process::Groove : Process::Rough; suggest(o, k.material); easeFeed(o, t); k.speed = o.cuttingSpeed; k.feed = t.threading() ? 0 : t.centre.empty() ? o.feed : centreFeed(t); if (o.process == Process::Rough) k.process = static_cast<int>(o.process); }
        data.push_back(k);
        table->insertRow(static_cast<int>(data.size()) - 1);
        put(static_cast<int>(data.size()) - 1);
        table->setCurrentCell(static_cast<int>(data.size()) - 1, 0);
    });
    QObject::connect(remove, &QPushButton::clicked, &d, [&] {
        const int r = table->currentRow();
        if (r < 0) return;
        data.erase(data.begin() + r);
        { const QSignalBlocker quiet(table); table->removeRow(r); }
        about->setText(what);
        look();
    });
    QObject::connect(ok, &QDialogButtonBox::accepted, &d, [&] {
        // Only the first of two would be used.
        for (std::size_t i = 1; i < data.size(); ++i) for (std::size_t j = 0; j < i; ++j) if (data[i].material == data[j].material && data[i].process == data[j].process) {
            table->setCurrentCell(static_cast<int>(i), 0);
            about->setText(Text::tr("There are two rows for %1, %2. Remove one of them, or change what it is for.").arg(materialName(data[i].material), data[i].process < 0 ? Text::tr("all processes") : processName(static_cast<Process>(data[i].process))));
            return;
        }
        d.accept();
    });
    for (int i = 0; i < static_cast<int>(data.size()); ++i) { table->insertRow(i); put(i); }
    if (!data.empty()) table->setCurrentCell(0, 0);
    look();
    showUnits(&d, t.inch);
    if (d.exec() != QDialog::Accepted) return {};
    return data;
}
