// Chucks and jaws in the document: the form for both spindles, with a picture of how the work is held.
#include "dialogs.hpp"
#include "measure_picture.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Chucks) };

struct Shown { Held held; Region stock; };

// The section above the end view, both on the same scale. Without the chuck it is the stock alone.
class ChuckPicture : public MeasurePicture {
public:
    std::function<Shown()> value;
    std::function<bool()> inch;
    ChuckPicture() { setMinimumSize(250, 330); }
protected:
    void draw(QPainter& p) override {
        const auto [h, stock] = value();
        const auto box = bounds(stock);
        if (!box) { p.setPen(Qt::white); p.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, h.on ? QString() : Text::tr("The chuck is off.")); return; }
        double radius = std::max(h.on ? h.diameter / 2 : 0.0, box->xMax);
        for (const HeldJaw& j : h.jaws) radius = std::max(radius, j.outer);
        const double back = h.on ? std::min(h.back(), box->zMin) : box->zMin, total = box->zMax - back;
        // Room for the measures: above the jaws, and to the right of the work.
        const double over = h.on ? 30 : 20, aside = h.on ? 56 : 24, half = height() / 2.0, middle = (half + over) / 2;
        const double k = std::min((width() - 10 - aside) / total, (half - over - 8) / (2 * radius)), left = 10 + (width() - 10 - aside - total * k) / 2;
        const auto at = [&](Point q, double side) { return QPointF(left + (q.z - back) * k, middle - side * q.x * k); };
        const auto fill = [&](const Region& r, const QColor& c) {
            p.setPen(QPen(QColor("#33424f"), 1));
            p.setBrush(c);
            for (const double side : {1.0, -1.0}) {
                QPainterPath path;
                for (const Polyline& l : r) { QPolygonF q; for (const Point c2 : l) q << at(c2, side); path.addPolygon(q); path.closeSubpath(); }
                p.drawPath(path);
            }
        };
        const QColor metal("#9aa7b2"), jaw("#d9a441"), work("#8fb4d6");
        fill(stock, work);
        if (h.on) fill(h.body(), metal);
        // The first jaw is shown up, and the jaw that is nearest straight across is shown down.
        if (h.on && !h.jaws.empty()) {
            const auto draw = [&](const HeldJaw& j, double side) { p.setPen(QPen(QColor("#33424f"), 1)); p.setBrush(jaw); for (const Polyline& l : unite(h.jaw(j, false), {})) { QPolygonF q; for (const Point c : l) q << at(c, side); p.drawPolygon(q); } };
            draw(h.jaws.front(), 1);
            if (h.jaws.size() > 1) draw(*std::ranges::min_element(h.jaws, {}, [&](const HeldJaw& j) { return std::abs(std::abs(std::remainder(j.angle - h.jaws.front().angle, 360.0)) - 180); }), -1);
        }
        p.setPen(QPen(theme().dark ? theme().error : theme().error.lighter(160), 1.5)); // the picture is dark in both themes
        const double z0 = left - back * k;
        if (z0 > 0 && z0 < width()) { p.drawLine(QPointF(z0, 20), QPointF(z0, half - 4)); p.drawText(QPointF(std::min(z0 + 3, width() - 20.0), h.on ? half - 6 : 16), "Z0"); }
        if (h.on && !h.jaws.empty()) {
            const HeldJaw& first = h.jaws.front();
            const double end = box->zMax, edge = h.workRadius > 0 ? h.workRadius : box->xMax;
            const auto mm = [&](double v) { return len(v, inch && inch()); };
            if (h.step > 0) measure(p, at({h.front - h.step, first.outer}, 1), at({h.front, first.outer}, 1), 10, mm(h.step), "grip");
            if (first.grip > 0) measure(p, at({h.front, first.grip}, -1), at({h.front, first.grip}, 1), -std::max(0.0, end - h.front) * k - 22, QStringLiteral("⌀") + mm(2 * first.grip), "diameter");
            if (end - h.front > 0.01) measure(p, at({h.front, edge}, -1), at({end, edge}, -1), -14, mm(end - h.front), "front");
        }
        // End view, from the side of the tool. The angles go from X+, which is up.
        p.save();
        p.translate(width() / 2.0, half * 1.5);
        p.setPen(QPen(QColor("#33424f"), 1));
        const auto circle = [&](double r, const QColor& c) { p.setBrush(c); p.drawEllipse(QPointF(0, 0), r * k, r * k); };
        if (h.on) { circle(h.diameter / 2, metal); circle(h.bore / 2, QColor("#5d6a75")); }
        int n = 0;
        if (h.on) for (const HeldJaw& j : h.jaws) {
            p.save();
            p.rotate(-j.angle);
            p.setBrush(jaw);
            if (h.segments) {
                const double off = std::asin(std::min(1.0, h.gap / 2 / std::max(1.0, j.grip))) * 180 / std::numbers::pi, a = -j.right + off, sweep = j.left + j.right - 2 * off;
                QPainterPath path;
                const auto square = [&](double r) { return QRectF(-r * k, -r * k, 2 * r * k, 2 * r * k); };
                path.arcMoveTo(square(j.outer), 90 - a - sweep);
                path.arcTo(square(j.outer), 90 - a - sweep, sweep);
                path.arcTo(square(j.grip), 90 - a, -sweep);
                path.closeSubpath();
                p.drawPath(path);
            } else drawJawEnd(p, h, j, k, jaw);
            p.setPen(Qt::black);
            p.drawText(QRectF(-12, -j.outer * k + 1, 24, 14), Qt::AlignCenter, QString::number(++n));
            p.restore();
        }
        circle(h.on && h.workRadius > 0 ? h.workRadius : box->xMax, work);
        if (!h.on && box->xMin > 0.001) circle(box->xMin, theme().sky);
        p.restore();
    }
};
} // namespace

QString jawName(JawKind k) {
    switch (k) {
    case JawKind::Soft: return Text::tr("Soft, standard height");
    case JawKind::Hard: return Text::tr("Hard, with a step");
    case JawKind::SoftHigh: return Text::tr("Soft, high");
    case JawKind::Own: return Text::tr("Own measures");
    case JawKind::Segment: return Text::tr("Segment jaws");
    case JawKind::Drawn: return Text::tr("Drawn jaws");
    }
    return {};
}

Sheet<std::array<Chucking, 2>> chuckEditor(const std::array<Chucking, 2>& start, const Machine& machine, const StockOf& stock) {
    // The form only writes what the user changes, so an untouched one gives back exactly what it got.
    auto state = std::make_shared<std::array<Chucking, 2>>(start);
    auto* w = new QWidget;
    auto* all = new QVBoxLayout(w);
    auto* choice = new QHBoxLayout;
    auto* stack = new QStackedWidget;
    all->addLayout(choice);
    all->addWidget(stack);
    std::vector<std::function<void()>> pages;
    for (int side = 0; side < machine.spindles; ++side) {
        const auto s = static_cast<std::size_t>(side);
        auto* pick = new QRadioButton(side ? Text::tr("Second spindle") : Text::tr("Main spindle"));
        pick->setObjectName(QStringLiteral("spindle%1").arg(side));
        pick->setChecked(side == 0);
        QObject::connect(pick, &QRadioButton::toggled, stack, [stack, side](bool on) { if (on) stack->setCurrentIndex(side); });
        choice->addWidget(pick);

        auto* page = new QWidget;
        page->setObjectName(QStringLiteral("chuckPage%1").arg(side));
        page->setProperty("spindle", side);
        auto* columns = new QHBoxLayout(page);
        columns->setContentsMargins(0, 0, 0, 0);
        auto* one = new QFormLayout, *two = new QFormLayout;
        columns->addLayout(one);
        columns->addLayout(two);
        auto* last = new QVBoxLayout;
        columns->addLayout(last, 1);
        const auto busy = std::make_shared<bool>(false);
        const auto refresh = std::make_shared<std::function<void()>>();
        // Every change goes through here, and then everything is shown again.
        const auto change = [state, s, busy, refresh](const std::function<void(Chucking&)>& f) { if (*busy) return; f((*state)[s]); (*refresh)(); };
        const auto held = [state, s, machine, stock, side] { const Chucking& c = (*state)[s]; const Region r = stock ? stock(side) : Region{}; return Shown{hold(c, machine.chuck(c.chuck), r), r}; };

        const auto box = [&](const char* name, double lo, double hi, const QString& unit = QStringLiteral(" mm")) {
            auto* b = unitBox(unit, 2);
            b->setObjectName(name);
            b->setRange(lo, hi);
            b->setButtonSymbols(QAbstractSpinBox::NoButtons);
            b->setKeyboardTracking(false);
            return b;
        };
        auto* on = new QCheckBox(Text::tr("Show and check the chuck"));
        on->setObjectName("on");
        auto* chuck = new QComboBox;
        chuck->setObjectName("chuck");
        for (const ChuckType& c : machine.chucks) if (c.fits(side)) chuck->addItem(QString::fromStdString(c.name), QString::fromStdString(c.id));
        if (const std::string& id = start[s].chuck; !id.empty() && chuck->findData(QString::fromStdString(id)) < 0) { // no longer on the machine
            const ChuckType* t = machine.chuck(id);
            chuck->addItem(Text::tr("%1 (not on this spindle in the MDD)").arg(QString::fromStdString(t ? t->name : id)), QString::fromStdString(id));
        }
        auto* jaws = new QComboBox;
        jaws->setObjectName("jaws");
        for (int k = 0; k < kJawKinds; ++k) jaws->addItem(jawName(static_cast<JawKind>(k)));
        auto* step = new QComboBox;
        step->setObjectName("holdStep");
        step->setToolTip(Text::tr("The step of the drawn jaw that the work stands in. The jaws move so that this step reaches the work."));
        // A new drawing starts with the measures that are in the form.
        const auto drawing = [=] {
            const Chucking& c = (*state)[s];
            JawShape j;
            if (c.drawn) j = *c.drawn;
            else {
                const Held h = held().held;
                const double d = h.jaws.empty() ? 80 : std::max(20.0, 2 * h.jaws.front().grip);
                j.length = c.jawLength; j.width = c.jawWidth; j.height = std::max(c.jawHeight, 10.0); j.endRadius = c.endRadius;
                j.steps = {{std::min(c.grip, j.height), std::round(d * 100) / 100, 0, 0}};
                j.inner = std::max(0.0, j.steps[0].diameter - std::min(30.0, 0.5 * j.length));
            }
            if (const auto made = editJaw(page->window(), j, c.holdStep, c.count)) change([&](Chucking& to) { to.useJaw(made->first, made->second); });
        };
        auto* draw = new QPushButton(Text::tr("Draw jaws…"));
        draw->setObjectName("drawJaws");
        draw->setToolTip(Text::tr("Opens a window where you draw your own jaws with steps, angles and radii, and save them as files."));
        QObject::connect(draw, &QPushButton::clicked, page, drawing);
        QObject::connect(step, &QComboBox::activated, page, [=](int k) { change([&](Chucking& c) { if (c.drawn) c.useJaw(JawShape(*c.drawn), k); }); });
        QObject::connect(on, &QCheckBox::toggled, page, [=](bool v) {
            change([&](Chucking& c) {
                c.on = v;
                if (const ChuckType* t = machine.standardChuck(side); v && c.chuck.empty() && t) { c.chuck = t->id; c.fitJaws(t->diameter); }
            });
        });
        QObject::connect(chuck, &QComboBox::activated, page, [=] { change([&](Chucking& c) { c.chuck = chuck->currentData().toString().toStdString(); if (const ChuckType* t = machine.chuck(c.chuck)) c.fitJaws(t->diameter); }); });
        QObject::connect(jaws, &QComboBox::activated, page, [=](int k) {
            const Chucking& now = (*state)[s];
            if (static_cast<JawKind>(k) == JawKind::Drawn) { if (now.drawn) change([](Chucking& c) { c.useJaw(JawShape(*c.drawn), c.holdStep); }); else { (*refresh)(); drawing(); } return; }
            change([&](Chucking& c) { c.jaws = static_cast<JawKind>(k); if (const ChuckType* t = machine.chuck(c.chuck)) c.fitJaws(t->diameter); }); });
        one->addRow(on);
        one->addRow(Text::tr("Chuck"), chuck);
        one->addRow(Text::tr("Jaws"), jaws);
        one->addRow(draw);
        one->addRow(Text::tr("The work stands in step"), step);

        const auto plain = [&](QFormLayout* to, const QString& label, QDoubleSpinBox* b, double Chucking::* field, bool own = false) {
            to->addRow(label, b);
            QObject::connect(b, &QDoubleSpinBox::valueChanged, page, [=](double v) { change([&](Chucking& c) { c.*field = v; if (own && c.jaws != JawKind::Segment) c.jaws = JawKind::Own; }); });
        };
        // Unticked, the value is worked out from the stock, and shown.
        const auto automatic = [&](const QString& label, const char* name, double lo, double hi, std::optional<double> Chucking::* field, const std::function<double(const Held&)>& worked) {
            auto* tick = new QCheckBox;
            tick->setObjectName(QByteArray(name) + "On");
            auto* b = takes(box(name, lo, hi), QByteArray(name) == "front" ? Takes::Z : QByteArray(name) == "diameter" ? Takes::Diameter : Takes::Radius);
            one->addRow(label, rowWidget({tick, b}));
            QObject::connect(tick, &QCheckBox::toggled, page, [=](bool v) { change([&](Chucking& c) { c.*field = v ? std::optional(b->specialValueText().isEmpty() ? b->value() : 0.0) : std::nullopt; }); });
            QObject::connect(b, &QDoubleSpinBox::valueChanged, page, [=](double v) { change([&](Chucking& c) { c.*field = v; }); });
            return [=](const Chucking& c, const Held& h) {
                const auto& v = c.*field;
                tick->setChecked(v.has_value());
                b->setEnabled(v.has_value());
                const bool known = v || h.on; // else the field is empty: a zero would look like a measure
                b->setSpecialValueText(known ? QString() : QStringLiteral(" "));
                b->setValue(v ? *v : known ? worked(h) : b->minimum());
            };
        };
        auto* grip = box("grip", 0.5, 500);
        plain(one, Text::tr("The work goes into the jaws"), grip, &Chucking::grip);
        auto* fastest = unitBox(Text::tr(" rpm"), 0);
        fastest->setObjectName("clampRpm");
        fastest->setRange(0, 20000);
        fastest->setButtonSymbols(QAbstractSpinBox::NoButtons);
        fastest->setKeyboardTracking(false);
        fastest->setSpecialValueText(Text::tr("Not known"));
        fastest->setToolTip(Text::tr("The fastest this work may turn in these jaws. It is yours to decide: NordCAM does not work out how hard the jaws hold. Operations that go faster turn red. It counts also when the chuck is not shown. The limits of the chuck and the spindle are in the machine definition (MDD)."));
        const auto front = automatic(Text::tr("Z of the front of the jaws"), "front", -5000, 5000, &Chucking::front, [](const Held& h) { return h.front; });
        const auto diameter = automatic(Text::tr("Clamping diameter"), "diameter", 0, 2000, &Chucking::diameter, [](const Held& h) { return h.jaws.empty() ? 0 : 2 * h.jaws.front().grip; });
        const auto inner = automatic(Text::tr("From the centre to the jaws"), "inner", 0, 1000, &Chucking::inner, [](const Held& h) { return h.jaws.empty() ? 0 : h.jaws.front().inner; });
        auto* closer = new QPushButton(Text::tr("Closer to the centre")), *further = new QPushButton(Text::tr("Further out"));
        closer->setObjectName("closer");
        further->setObjectName("further");
        for (const auto& [b, by] : {std::pair{closer, -1.0}, {further, 1.0}}) {
            b->setToolTip(Text::tr("Moves all the jaws 1 mm"));
            QObject::connect(b, &QPushButton::clicked, page, [=] {
                const Held h = held().held;
                if (!h.on || h.jaws.empty()) return;
                change([&](Chucking& c) {
                    std::optional<double> shared = c.inner; // of the jaws that do not have a place of their own
                    for (std::size_t i = 0; i < h.jaws.size(); ++i) {
                        if (c.each && i < c.places.size() && c.places[i].radius) c.places[i].radius = std::max(0.0, *c.places[i].radius + by);
                        else if (!shared) shared = h.jaws[i].inner;
                    }
                    if (shared) c.inner = std::max(0.0, *shared + by);
                });
            });
        }
        one->addRow(rowWidget({closer, further}));
        plain(one, Text::tr("Largest spindle speed"), fastest, &Chucking::maxRpm);
        auto* lowest = new QLabel;
        lowest->setObjectName("lowestRpm");
        lowest->setWordWrap(true);
        setLook(lowest, "dim");
        one->addRow(lowest);

        auto* count = new WholeBox;
        count->setObjectName("count");
        count->setRange(1, kMaxJaws);
        two->addRow(Text::tr("Number of jaws"), count);
        QObject::connect(count, &QSpinBox::valueChanged, page, [=](int v) { change([&](Chucking& c) { c.count = v; }); });
        auto* angle = box("angle", -360, 360, QStringLiteral("°"));
        angle->setToolTip(Text::tr("From X+ when C is at 0"));
        plain(two, Text::tr("Angle of the first jaw"), angle, &Chucking::angle);
        auto* length = box("jawLength", 5, 1000), *width = box("jawWidth", 2, 1000), *height = box("jawHeight", 2, 1000), *outside = takes(box("segmentDiameter", 20, 2000), Takes::Diameter), *gap = box("segmentGap", 0, 100), *top = takes(box("endRadius", 0, 1000), Takes::Radius);
        plain(two, Text::tr("Jaw length, along the radius"), length, &Chucking::jawLength, true);
        plain(two, Text::tr("Jaw width"), width, &Chucking::jawWidth, true);
        plain(two, Text::tr("Jaw height, from the chuck"), height, &Chucking::jawHeight, true);
        plain(two, Text::tr("Outside diameter of the segments"), outside, &Chucking::segmentDiameter);
        plain(two, Text::tr("Gap between the segments"), gap, &Chucking::segmentGap);
        top->setSpecialValueText(Text::tr("Flat"));
        top->setToolTip(Text::tr("The end of the jaw that is farthest from the work, seen along the spindle. With the same radius as the chuck it follows the outside of the chuck. It decides how far out the corners reach when the jaws turn."));
        plain(two, Text::tr("Radius of the outer end of the jaws"), top, &Chucking::endRadius);
        auto* each = new QCheckBox(Text::tr("Place each jaw by itself"));
        each->setObjectName("each");
        QObject::connect(each, &QCheckBox::toggled, page, [=](bool v) { change([&](Chucking& c) { c.each = v; }); });
        two->addRow(each);
        auto* table = new QTableWidget(0, 2);
        table->setObjectName("places");
        table->setHorizontalHeaderLabels({Text::tr("From the centre"), Text::tr("Angle")});
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->setFixedHeight(130);
        table->setToolTip(Text::tr("An empty field follows the others."));
        QObject::connect(table, &QTableWidget::cellChanged, page, [=](int r, int column) {
            const QString text = table->item(r, column)->text().trimmed();
            const auto typed = sumOf(text);
            const double v = column ? typed.value_or(0) : typedLength(typed.value_or(0));
            change([&](Chucking& c) {
                if (static_cast<int>(c.places.size()) <= r) c.places.resize(static_cast<std::size_t>(r) + 1);
                JawPlace& p = c.places[static_cast<std::size_t>(r)];
                if (typed || text.isEmpty()) (column ? p.angle : p.radius) = typed && std::abs(v) <= 1000 && (column || v >= 0) ? std::optional(v) : std::nullopt;
            });
        });
        two->addRow(table);

        auto* picture = new ChuckPicture;
        picture->value = held;
        const auto inch = [grip] { return static_cast<const LengthBox*>(grip)->inch(); }; // also while the unit of the document is being changed
        const auto withUnit = [inch](double v) { return len(v, inch()) + (inch() ? " in" : " mm"); };
        picture->inch = inch;
        for (const char* name : {"grip", "front", "diameter"}) picture->explains(page->findChild<QDoubleSpinBox*>(name), name);
        last->addWidget(picture, 1);
        auto* out = new QLabel;
        out->setObjectName("stickOut");
        out->setWordWrap(true);
        two->addRow(out); // here is room for it
        auto* note = new QLabel;
        note->setObjectName("note");
        note->setWordWrap(true);
        note->setMinimumHeight(48);
        last->addWidget(note);

        *refresh = [=] {
            const Chucking& c = (*state)[s];
            const Held h = held().held;
            *busy = true;
            on->setChecked(c.on);
            chuck->setCurrentIndex(chuck->findData(QString::fromStdString(c.chuck)));
            jaws->setItemText(static_cast<int>(JawKind::Drawn), c.drawn && !c.drawn->name.empty() ? Text::tr("Drawn: %1").arg(QString::fromStdString(c.drawn->name)) : jawName(JawKind::Drawn));
            jaws->setCurrentIndex(static_cast<int>(c.jaws));
            step->clear();
            if (const JawShape* own = c.shape()) for (std::size_t k = 0; k < own->steps.size(); ++k) step->addItem(QStringLiteral("%1: ⌀%2").arg(k + 1).arg(len(own->steps[k].diameter)));
            step->setCurrentIndex(std::min(c.holdStep, step->count() - 1));
            one->setRowVisible(step, step->count() > 0);
            grip->setValue(c.grip);
            fastest->setValue(c.maxRpm);
            lowest->setText(limitText(rpmLimit(machine, *state, side)) + (c.on ? QString() : " " + Text::tr("The limit of the chuck counts only when the chuck is shown and checked.")));
            front(c, h); diameter(c, h); inner(c, h);
            count->setValue(c.count); angle->setValue(c.angle); length->setValue(c.jawLength); width->setValue(c.jawWidth); height->setValue(c.jawHeight);
            outside->setValue(c.segmentDiameter); gap->setValue(c.segmentGap); top->setValue(c.endRadius); each->setChecked(c.each);
            const bool segments = c.jaws == JawKind::Segment;
            for (QWidget* x : {length, width, top}) two->setRowVisible(x, !segments);
            for (QWidget* x : {outside, gap}) two->setRowVisible(x, segments);
            two->setRowVisible(table, c.each);
            table->setRowCount(c.count);
            for (int r = 0; r < c.count; ++r) for (int column = 0; column < 2; ++column) {
                const JawPlace p = r < static_cast<int>(c.places.size()) ? c.places[static_cast<std::size_t>(r)] : JawPlace{};
                const auto& v = column ? p.angle : p.radius;
                if (!table->item(r, column)) table->setItem(r, column, new QTableWidgetItem);
                table->item(r, column)->setText(v ? column ? num(*v) : len(*v) : QString());
            }
            for (QWidget* x : std::initializer_list<QWidget*>{chuck, jaws, draw, step, grip, closer, further, count, angle, length, width, height, outside, gap, top, each, table}) x->setEnabled(c.on);
            for (const char* name : {"frontOn", "diameterOn", "innerOn"}) page->findChild<QCheckBox*>(name)->setEnabled(c.on);
            for (const char* name : {"front", "diameter", "inner"}) if (!c.on) page->findChild<QDoubleSpinBox*>(name)->setEnabled(false);
            closer->setText(Text::tr("Closer to the centre") + " (" + withUnit(1) + ")");
            further->setText(Text::tr("Further out") + " (" + withUnit(1) + ")");
            const auto size = bounds(held().stock);
            const double beyond = size && h.on && !h.jaws.empty() ? size->zMax - h.front : 0, thick = size ? 2 * (h.workRadius > 0 ? h.workRadius : size->xMax) : 0;
            out->setText(beyond > 0.01 && thick > 0 ? Text::tr("The stock sticks %1 out of the jaws (%2 × the diameter).").arg(withUnit(beyond), num(beyond / thick, 1)) : QString());
            out->setVisible(!out->text().isEmpty());
            QString t;
            if (!c.on) t = Text::tr("The chuck is off.") + " ";
            if (h.on && !h.jaws.empty()) {
                const auto [least, most] = std::ranges::minmax(h.jaws, {}, &HeldJaw::grip);
                if (h.workRadius <= 0) t = Text::tr("The jaws do not reach the workpiece.");
                else if (h.workRadius - least.grip > 0.5) t = Text::tr("The jaws go %1 into the workpiece.").arg(withUnit(h.workRadius - least.grip));
                else if (most.grip - h.workRadius > 0.5) t = Text::tr("There are %1 of air between a jaw and the workpiece.").arg(withUnit(most.grip - h.workRadius));
                if (!t.isEmpty()) t = "<span style='color:" + theme().warn.name() + "'>" + t + "</span>";
                else t = c.shape() ? Text::tr("The jaws are drawn. The step that is chosen decides how far out they stand.") : Text::tr("The measures are typical ones. Correct them after your own chuck and jaws.");
            } else if (machine.standardChuck(side) == nullptr) t += Text::tr("No chuck is chosen for this spindle in the machine definition (MDD).");
            note->setText(t);
            picture->update();
            *busy = false;
        };
        (*refresh)();
        pages.push_back(*refresh);
        stack->addWidget(page);
    }
    choice->addStretch(1);
    Sheet<std::array<Chucking, 2>> sheet{w, [state] { return *state; }};
    sheet.again = [pages] { for (const auto& f : pages) f(); };
    return sheet;
}
