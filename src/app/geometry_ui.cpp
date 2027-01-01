#include "geometry_ui.hpp"
#include "cad/solids.hpp"
#include "icons.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QGridLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPainterPath>
#include <QPushButton>
#include <QShortcut>
#include <QTableWidget>
#include <algorithm>

using namespace nc;

namespace {
constexpr double kPi = std::numbers::pi;
QDoubleSpinBox* spin(double v, bool length = true) {
    auto* b = unitBox(length ? QStringLiteral(" mm") : QString(), 4);
    b->setRange(-99999, 99999);
    b->setValue(v);
    b->setButtonSymbols(QAbstractSpinBox::NoButtons);
    b->setMinimumWidth(84);
    b->setFocusPolicy(Qt::StrongFocus);
    return b;
}
Element asLine(const LineAnswer& a) { Element e; e.kind = Kind::Line; e.p = a.p; e.angle = a.angle; return e; }
Element asCircle(const CircleAnswer& a) { Element e; e.kind = Kind::Circle; e.p = a.centre; e.radius = a.radius; return e; }
Element asPoint(Point p) { Element e; e.p = p; return e; }
Point polar(Point c, double deg, double r) { return c + Point{r * std::cos(radians(deg)), r * std::sin(radians(deg))}; }
} // namespace

// ---- Dialog with fields -----------------------------------------------------
FormPalette::FormPalette(QWidget* owner) : Palette(QString(), owner) {
    setObjectName("palette");
    problem_ = new QLabel;
    setLook(problem_, "problem");
    problem_->setWordWrap(true);
    problem_->hide();
    place({450, 240});
    connect(this, &Palette::escaped, this, &FormPalette::finished);
}
void FormPalette::show(const Form& f, const QString& h, const QString& v, double scale) {
    form_ = f;
    scale_ = scale;
    setTitle(f.title);
    rows_.clear();
    edits_.clear();
    if (content_) { body()->removeWidget(content_); body()->removeWidget(problem_); content_->hide(); content_->deleteLater(); }
    content_ = new QWidget;
    auto* line = new QHBoxLayout(content_);
    line->setContentsMargins(0, 0, 0, 0);
    auto* left = new QFormLayout;
    line->addLayout(left, 1);
    if (!f.note.isEmpty()) { auto* n = new QLabel(f.note); n->setWordWrap(true); n->setMinimumWidth(260); left->addRow(n); }
    for (const QString& p : f.points) {
        Row r{new QToolButton, takes(spin(0), Takes::H), takes(spin(0), Takes::V)};
        r.v->setProperty("scale", scale); // the field may show diameters
        r.typed->setText(p);
        r.typed->setCheckable(true);
        r.typed->setToolTip(tr("Pressed: type the coordinates. Not pressed: use points selected in the workspace."));
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        r.h->setAccessibleName(p + " " + h); r.v->setAccessibleName(p + " " + v);
        l->addWidget(new QLabel(h)); l->addWidget(r.h); l->addWidget(new QLabel(v)); l->addWidget(r.v);
        left->addRow(r.typed, w);
        connect(r.typed, &QToolButton::toggled, this, [r](bool on) { r.h->setEnabled(on); r.v->setEnabled(on); });
        rows_.push_back(r);
    }
    static const QSet<QString> plain{"a", "a0", "a1", "angle", "count", "k", "n", "nh", "nv", "pressure", "sides", "teeth"}; // angles, counts and factors
    for (const Field& d : f.fields) {
        QWidget* w = nullptr;
        if (d.type == Field::Number) {
            static const std::map<QString, Takes> kinds{{"at", Takes::Nothing}, {"r", Takes::Radius}, {"r0", Takes::Radius}, {"r1", Takes::Radius}, {"radius", Takes::Radius}, {"fillet", Takes::Radius}, {"root", Takes::Radius}, {"tip", Takes::Radius},
                                                        {"diameter", Takes::Diameter}, {"pitch", Takes::Diameter}, {"a", Takes::Angle}, {"angle", Takes::Angle}, {"a0", Takes::Angle}, {"a1", Takes::Angle}};
            auto* b = spin(d.value, !plain.contains(d.key));
            if (const auto k = kinds.find(d.key); k != kinds.end()) takes(b, k->second);
            if (d.label == h) takes(b, Takes::H); // a place, and not a size
            if (d.label == v) { takes(b, Takes::V); b->setProperty("scale", scale); }
            w = b;
        }
        else if (d.type == Field::Check) { auto* c = new QCheckBox(d.label); c->setChecked(d.value != 0); w = c; }
        else if (d.type == Field::Choice) { auto* c = new QComboBox; c->addItems(d.choices); c->setCurrentIndex(static_cast<int>(d.value)); if (!d.text.isEmpty()) c->setCurrentText(d.text); c->setMaxVisibleItems(20); w = c; }
        else { auto* e = new QLineEdit(d.text); e->setMinimumWidth(180); w = e; }
        edits_[d.key] = w;
        if (auto* s = qobject_cast<QDoubleSpinBox*>(w)) connect(s, &QDoubleSpinBox::valueChanged, this, &FormPalette::changed);
        if (auto* c = qobject_cast<QCheckBox*>(w)) connect(c, &QCheckBox::toggled, this, &FormPalette::changed);
        if (auto* c = qobject_cast<QComboBox*>(w)) connect(c, &QComboBox::currentIndexChanged, this, &FormPalette::changed);
        if (d.type == Field::Check) left->addRow(w); else left->addRow(d.label, w);
    }
    auto* buttons = new QVBoxLayout;
    line->addLayout(buttons);
    if (f.stays) {
        auto* many = iconButton(uiIcon("many"), tr("Create and continue (Shift+Enter)"), tr("Creates the feature and keeps the dialog open for the next one."));
        connect(many, &QToolButton::clicked, this, [this] { apply(true); });
        buttons->addWidget(many);
        auto* one = iconButton(uiIcon("one"), tr("Create (Enter)"), tr("Creates the feature and goes back to the geometry palette."));
        connect(one, &QToolButton::clicked, this, [this] { apply(false); });
        buttons->addWidget(one);
    } else { // a name, a question or a list: nothing is drawn
        auto* ok = new QPushButton(tr("OK"));
        ok->setObjectName("ok");
        setBalloon(ok, "<b>" + tr("OK (Enter)") + "</b><br>" + tr("Does what the form says, and closes it. Esc closes it, and nothing is changed."));
        connect(ok, &QPushButton::clicked, this, [this] { apply(false); });
        buttons->addWidget(ok);
    }
    buttons->addStretch(1);
    body()->addWidget(content_);
    body()->addWidget(problem_);
    problem_->hide();
    problem_->clear();
    setTyped(true);
    offerPoints(selected_);
    open();
    activateWindow();
    if (!edits_.empty() && !f.fields.empty()) { auto* w = edits_[f.fields[0].key]; w->setFocus(); if (auto* s = qobject_cast<QDoubleSpinBox*>(w)) s->selectAll(); }
    else if (!rows_.empty()) { rows_[0].h->setFocus(); rows_[0].h->selectAll(); }
}
void FormPalette::offerPoints(const std::vector<Point>& s) {
    selected_ = s;
    const std::size_t need = form_.anyNumber ? 1 : rows_.size();
    if (rows_.empty() || s.size() < need) return;
    setTyped(false);
    for (std::size_t i = 0; i < rows_.size() && i < s.size(); ++i) { rows_[i].h->setValue(s[i].z); rows_[i].v->setValue(s[i].x * scale_); }
}
void FormPalette::setTyped(bool on) { for (const Row& r : rows_) { r.typed->setChecked(on); r.h->setEnabled(on); r.v->setEnabled(on); } }
void FormPalette::setPoint(int i, Point p) { const Row& r = rows_[static_cast<std::size_t>(i)]; r.typed->setChecked(true); r.h->setValue(p.z); r.v->setValue(p.x * scale_); }
Point FormPalette::point(int i) const { const Row& r = rows_[static_cast<std::size_t>(i)]; return {r.h->value(), r.v->value() / scale_}; }
void FormPalette::set(const QString& key, double v) {
    QWidget* w = edits_[key];
    if (auto* s = qobject_cast<QDoubleSpinBox*>(w)) s->setValue(v);
    if (auto* c = qobject_cast<QCheckBox*>(w)) c->setChecked(v != 0);
    if (auto* c = qobject_cast<QComboBox*>(w)) c->setCurrentIndex(static_cast<int>(v));
}
void FormPalette::setText(const QString& key, const QString& t) { if (auto* e = qobject_cast<QLineEdit*>(edits_[key])) e->setText(t); }
Input FormPalette::values() const {
    Input in;
    for (const auto& [key, w] : edits_) {
        if (auto* s = qobject_cast<QDoubleSpinBox*>(w)) in.values[key] = s->value();
        if (auto* c = qobject_cast<QCheckBox*>(w)) in.values[key] = c->isChecked();
        if (auto* c = qobject_cast<QComboBox*>(w)) { in.values[key] = c->currentIndex(); in.texts[key] = c->currentText(); }
        if (auto* e = qobject_cast<QLineEdit*>(w)) in.texts[key] = e->text();
    }
    return in;
}
bool FormPalette::apply(bool stay) {
    for (const auto& [key, w] : edits_) if (auto* s = qobject_cast<QDoubleSpinBox*>(w)) s->interpretText();
    Input in = values();
    std::size_t next = 0;
    QString error;
    for (const Row& r : rows_) {
        r.h->interpretText();
        r.v->interpretText();
        if (r.typed->isChecked()) { in.points.push_back({r.h->value(), r.v->value() / scale_}); in.typed = true; }
        else if (next < selected_.size()) in.points.push_back(selected_[next++]);
        else error = tr("Select the points, or press the button in front to type them.");
    }
    if (form_.anyNumber && !in.typed) in.points = selected_;
    in.last = !stay;
    if (error.isEmpty()) error = form_.make(in);
    problem_->setText(error);
    problem_->setVisible(!error.isEmpty());
    if (!error.isEmpty()) return false;
    if (!stay) { emit applied(); close(); emit finished(); }
    return true;
}
void FormPalette::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) apply(form_.stays && (e->modifiers() & Qt::ShiftModifier));
    else { if (e->key() == Qt::Key_Escape) close(); Palette::keyPressEvent(e); }
}

// ---- Geometry palette ---------------------------------------------------------
GeometryUi::GeometryUi(Document& doc, Viewer* viewer, QWidget* owner) : QObject(owner), doc_(doc), viewer_(viewer), owner_(owner) {
    main_ = new Palette(tr("Geometry"), owner);
    dims_ = new Palette(tr("Dimensions"), owner);
    ask_ = new Palette(tr("Choose"), owner);
    form_ = new FormPalette(owner);
    expert_ = new ExpertPalette(doc, viewer, owner);
    main_->place({450, 96});
    dims_->place({820, 190});
    ask_->place({700, 210});
    build();
    connect(form_, &FormPalette::applied, this, [this] { if (draw_ == Draw::Line && clicked_.size() > 1) finishDraw(); }); // Enter ends the line
    connect(form_, &FormPalette::finished, this, &GeometryUi::back);
    connect(form_, &FormPalette::changed, this, [this] { // what is drawn with the mouse follows the form at once
        if (draw_ == Draw::None) return;
        drawInput_ = form_->values();
        viewer_->setSnap(drawInput_["grid"]);
    });
    connect(viewer_, &Viewer::selectionChanged, this, [this] {
        std::vector<Point> pts;
        for (const Element& e : picked().points) pts.push_back(e.p);
        form_->offerPoints(pts);
        if (measure_ && placing_.empty()) measureSelection();
    });
    viewer_->measureOf = [this](const Dimension& d) { return measure(doc_.state(), d); };
    viewer_->elementOf = [this](int id) { return doc_.state().sketch.find(id); };
    viewer_->coordinates = [this](Point p) { return h() + " " + len(p.z) + "   " + (doc_.state().lathe() ? doc_.state().setup.diameters ? QStringLiteral("X ⌀") : QStringLiteral("X R") : QStringLiteral("V ")) + len(p.x * doc_.state().vScale()); };
    connect(dims_, &Palette::closed, this, &GeometryUi::stopMeasuring);
    connect(dims_, &Palette::escaped, this, &GeometryUi::stopMeasuring);
    connect(viewer_, &Viewer::pointClicked, this, &GeometryUi::click);
    connect(viewer_, &Viewer::drawingFinished, this, [this] {
        if (measure_) return stopMeasuring();
        finishDraw();
        startDraw(Draw::None); // clicks select again
    });
    connect(viewer_, &Viewer::cursorMoved, this, [this](Point p) {
        if (!placing_.empty()) { Dimension d = placing_.front(); d.at = p; viewer_->previewDimension(d); return; }
        if (draw_ != Draw::None && !clicked_.empty()) viewer_->setPreview(drawn(p)); });
    connect(viewer_, &Viewer::candidatePicked, this, [this](int i) {
        if (!several_) std::fill(chosen_.begin(), chosen_.end(), false);
        chosen_[static_cast<std::size_t>(i)] = !chosen_[static_cast<std::size_t>(i)];
        showAnswers();
    });
    connect(ask_, &Palette::closed, this, [this] { expertAsks_ = false; answers_.clear(); viewer_->setCandidates({}, {}); });
    connect(expert_, &ExpertPalette::choose, this, [this](const std::vector<Point>& pts, int row, bool centre) {
        std::vector<Element> a;
        for (const Point p : pts) a.push_back(asPoint(p));
        choose(centre ? tr("Where is the centre of the arc?") : tr("Where do the features meet?"), a, false, [this, row](const std::vector<int>& i) { expert_->pick(row, i[0]); });
        expertAsks_ = ask_->isVisible();
    });
    connect(expert_, &ExpertPalette::settled, this, [this] { if (expertAsks_) ask_->close(); });
    connect(main_, &Palette::closed, this, [this] { back(); });
}
QString GeometryUi::h() const { return doc_.state().lathe() ? "Z" : "H"; }
QString GeometryUi::v() const { return !doc_.state().lathe() ? "V" : doc_.state().setup.diameters ? QStringLiteral("X⌀") : QStringLiteral("X R"); }

QString GeometryUi::edit(const QString& what, const std::function<QString(State&)>& f) {
    State n = doc_.state();
    if (const QString e = f(n); !e.isEmpty()) return e;
    viewer_->clearSelection();
    doc_.edit(what, [&](State& s) { s = std::move(n); });
    return {};
}
GeometryUi::Picked GeometryUi::picked() const {
    Picked out;
    for (const int id : viewer_->selection().geometry) if (const Element* e = doc_.state().sketch.find(id)) {
        (e->kind == Kind::Point ? out.points : e->kind == Kind::Line ? out.lines : e->kind == Kind::Circle ? out.circles : out.curves).push_back(*e);
        if (e->feature()) out.features.push_back(*e);
    }
    return out;
}
std::vector<OrderedShape> GeometryUi::shapes() const {
    std::vector<OrderedShape> out;
    for (const Element& e : picked().features)
        if (std::ranges::none_of(out, [&](const OrderedShape& s) { return std::ranges::find(s.features, e.id) != s.features.end(); })) out.push_back(doc_.state().sketch.connected(e.id));
    return out;
}
void GeometryUi::selectShape(int f) {
    if (expert_->isVisible()) { expert_->load(f); return; }
    const Element* e = doc_.state().sketch.find(f);
    if (e && !e->feature()) f = e->links[0];
    if (f) viewer_->select(doc_.state().sketch.connected(f).features, true);
    emit viewer_->selectionChanged();
}
void GeometryUi::choose(const QString& title, const std::vector<Element>& answers, bool several, std::function<void(std::vector<int>)> done) {
    expertAsks_ = false;
    if (answers.empty()) return report(tr("There is no solution for this selection."));
    if (answers.size() == 1) return done({0});
    answers_ = answers;
    chosen_.assign(answers.size(), false);
    several_ = several;
    done_ = std::move(done);
    ask_->setTitle(title);
    showAnswers();
    ask_->open();
    ask_->activateWindow();
}
void GeometryUi::showAnswers() {
    viewer_->setCandidates(answers_, chosen_);
    while (QLayoutItem* i = ask_->body()->takeAt(0)) { if (i->widget()) { i->widget()->hide(); i->widget()->deleteLater(); } delete i; }
    auto* note = new QLabel(several_ ? tr("Click one or more of the green solutions, then OK.") : tr("Click one of the green solutions, then OK."));
    ask_->body()->addWidget(note);
    const double k = doc_.state().vScale();
    for (std::size_t i = 0; i < answers_.size(); ++i) {
        const Element& e = answers_[i];
        QString t = QStringLiteral("%1:  %2 %3  %4 %5").arg(i + 1).arg(h(), len(e.p.z), v(), len(e.p.x * k));
        if (e.kind == Kind::Circle) t += "  R" + len(e.radius);
        if (e.kind == Kind::Line) t = QStringLiteral("%1:  %2°").arg(i + 1).arg(num(std::remainder(e.angle * 180 / kPi, 180.0)));
        auto* c = new QCheckBox(t);
        c->setChecked(chosen_[i]);
        connect(c, &QCheckBox::clicked, this, [this, i] { QMetaObject::invokeMethod(viewer_, [this, i] { emit viewer_->candidatePicked(static_cast<int>(i)); }, Qt::QueuedConnection); });
        ask_->body()->addWidget(c);
    }
    auto* ok = new QPushButton(tr("OK"));
    ok->setEnabled(std::ranges::count(chosen_, true) > 0);
    ok->setDefault(true);
    connect(ok, &QPushButton::clicked, this, [this] {
        std::vector<int> a;
        for (std::size_t i = 0; i < chosen_.size(); ++i) if (chosen_[i]) a.push_back(static_cast<int>(i));
        QMetaObject::invokeMethod(this, [this, a] { answer(a); }, Qt::QueuedConnection);
    });
    ask_->body()->addWidget(ok);
}
void GeometryUi::answer(const std::vector<int>& a) {
    const auto f = std::move(done_);
    done_ = nullptr;
    answers_.clear();
    viewer_->setCandidates({}, {});
    ask_->close();
    if (f && !a.empty()) f(a);
}

bool GeometryUi::connectSelected() {
    const auto sel = viewer_->selection().geometry;
    Connection c;
    const auto run = [this, sel](const std::vector<Point>& chosen) {
        Connection r;
        const QString e = edit(tr("Connect"), [&](State& s) { r = s.sketch.connect(sel, chosen); return r.result == Connection::Failed ? coreText(r.error) : r.result == Connection::Choose ? QStringLiteral("?") : QString(); });
        if (r.result == Connection::Failed) report(e);
        return r;
    };
    if (sel.empty()) { report(tr("Select two features, or a connected point.")); return false; }
    c = run({});
    if (c.result == Connection::Choose) {
        std::vector<Element> a;
        for (const Point p : c.choices) a.push_back(asPoint(p));
        choose(tr("Where do the features meet?"), a, true, [run, pts = c.choices](const std::vector<int>& i) { std::vector<Point> p; for (const int k : i) p.push_back(pts[static_cast<std::size_t>(k)]); run(p); });
    }
    return c.result != Connection::Failed;
}
void GeometryUi::reverseArcs() {
    const auto c = picked().circles;
    if (c.empty()) return report(tr("Select an arc first."));
    doc_.edit(tr("Reverse arc"), [&](State& s) { for (const Element& e : c) s.sketch.reverse(e.id); });
}
void GeometryUi::change(const QString& what, const std::function<void(Element&)>& f) {
    const auto sel = viewer_->selection().geometry;
    if (sel.empty()) return report(tr("Select geometry first."));
    doc_.edit(what, [&](State& s) { for (const int id : sel) f(*s.sketch.find(id)); });
}

void GeometryUi::back() {
    stopMeasuring();
    startDraw(Draw::None);
    viewer_->setMulti(false);
    for (auto& [n, p] : subs_) p->close();
    form_->close();
}
void GeometryUi::closeAll() {
    back();
    ask_->close();
    expert_->close();
    viewer_->setCandidates({}, {});
}
void GeometryUi::openForm(const Form& f) {
    std::vector<Point> pts;
    for (const Element& e : picked().points) pts.push_back(e.p);
    form_->offerPoints(pts);
    form_->show(f, h(), v(), doc_.state().vScale());
}
void GeometryUi::sub(const QString& name, const QString& title, const std::vector<Tool>& tools) {
    auto* p = new Palette(title, owner_);
    p->place({450, 196});
    p->under(main_);
    auto* row = new QHBoxLayout;
    for (const Tool& t : tools) {
        auto* b = iconButton(uiIcon(t.name), t.label, t.balloon);
        b->setObjectName(t.name);
        connect(b, &QToolButton::clicked, this, t.run);
        tools_[t.name] = t.run;
        row->addWidget(b);
    }
    auto* r = iconButton(uiIcon("return"), tr("Back (Esc)"), tr("Goes back to the geometry palette."));
    connect(r, &QToolButton::clicked, this, &GeometryUi::back);
    connect(p, &Palette::escaped, this, &GeometryUi::back);
    connect(p, &Palette::closed, this, [this] { startDraw(Draw::None); viewer_->setMulti(false); });
    row->addSpacing(8);
    row->addWidget(r);
    p->body()->addLayout(row);
    subs_[name] = p;
}
void GeometryUi::press(const QString& t) { if (const auto i = tools_.find(t); i != tools_.end()) i->second(); }

// The buttons of the main palette look at what is selected first.
void GeometryUi::smart(int button) {
    const Picked p = picked();
    const auto open = [this](const QString& n) { back(); viewer_->setMulti(true); subs_[n]->open(); };
    switch (button) {
    case 1:
        if (p.features.size() == 2) return press("p_cross");
        return open("point");
    case 2:
        if (p.points.size() == 2 && p.features.empty()) { open("line"); return press("l_two"); }
        if (p.circles.size() + p.points.size() == 2 && !p.circles.empty() && p.lines.empty()) {
            const auto r = [](const Element& e) { return e.kind == Kind::Circle ? e.radius : 0.0; };
            const Element a = p.circles[0], b = p.circles.size() == 2 ? p.circles[1] : p.points[0];
            std::vector<Element> lines;
            for (const LineAnswer& l : tangentLines(a.p, r(a), b.p, r(b))) lines.push_back(asLine(l));
            return choose(tr("Which tangent line?"), lines, true, [this, lines](const std::vector<int>& i) {
                report(edit(tr("Line"), [&](State& s) { for (const int k : i) { const Element& l = lines[static_cast<std::size_t>(k)]; s.pen().line(l.p, l.angle); } return QString(); }));
            });
        }
        return open("line");
    case 3:
        if (p.points.size() + p.lines.size() + p.circles.size() == 3) return press("c_three");
        if (p.points.size() == 2 && p.features.empty()) { open("circle"); return press("c_two"); }
        if (p.points.size() + p.lines.size() + p.circles.size() == 2) { open("circle"); return press("c_touch"); }
        return open("circle");
    case 4: return open("shape");
    case 5: return open("curve");
    case 6: return p.points.empty() ? report(tr("Select one or more connected points first.")) : open("corner");
    case 7: return fromSolids();
    case 8:
        if (draw_ != Draw::None) startDraw(Draw::None);
        connectSelected();
        return;
    default: back(); expert_->begin(); return;
    }
}

void GeometryUi::fromSolids() { back(); subs_["solidgeo"]->open(); }

bool GeometryUi::take(Take how) {
    const State& s = doc_.state();
    const cad::Plane plane = s.plane();
    const auto sel = viewer_->selection();
    cad::Extracted all;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    std::string error;
    std::vector<cad::Hole> holes;
    if (how == Take::Picked) {
        auto r = cad::project(sel.shapes, plane);
        if (r) all = std::move(*r); else error = r.error();
    } else {
        std::vector<const Body*> bodies;
        for (const Body& b : s.bodies) if (std::ranges::find(sel.bodies, b.uid) != sel.bodies.end() || (sel.bodies.empty() && b.visible)) bodies.push_back(&b);
        if (bodies.empty()) error = "Select a model first.";
        for (const Body* b : bodies) {
            if (!error.empty()) break;
            if (how == Take::Holes) { auto r = cad::holes(b->shape, plane, s.setup.tolerance); if (r) holes.insert(holes.end(), r->begin(), r->end()); else error = r.error(); continue; }
            auto r = how == Take::Section ? cad::section(b->shape, plane) : how == Take::Spun ? cad::spun(b->shape, plane, 24) : cad::silhouette(b->shape, plane, s.setup.tolerance);
            if (!r) { error = r.error(); break; }
            all.segments.insert(all.segments.end(), r->segments.begin(), r->segments.end());
        }
    }
    QApplication::restoreOverrideCursor();
    if (!error.empty()) { report(coreText(error)); return false; }
    std::vector<int> made;
    report(edit(tr("Geometry from model"), [&](State& n) {
        made = n.addExtracted(all);
        for (const cad::Hole& o : holes) { made.push_back(n.pen().point(o.centre)); made.push_back(n.pen().circle(o.centre, o.radius)); }
        return QString();
    }));
    return true;
}

void GeometryUi::startDraw(Draw d) {
    if (d != Draw::None) stopMeasuring();
    draw_ = d;
    clicked_.clear();
    viewer_->setPreview({});
    viewer_->setDrawing(d != Draw::None);
    emit hint(d == Draw::None ? QString() : d == Draw::Line ? tr("Click from point to point. Double-click or right-click ends. A click on the first point closes the shape.")
              : d == Draw::Point ? tr("Click to place points. Right-click ends.") : tr("Click, move the mouse, and click again. Right-click ends."));
}
std::vector<Segment> GeometryUi::drawn(std::optional<Point> cursor) const {
    std::vector<Point> p = clicked_;
    if (cursor) p.push_back(*cursor);
    if (p.size() < 2) return {};
    const Point a = p[0], b = p[1];
    std::vector<Segment> out;
    if (draw_ == Draw::Line) { for (std::size_t i = 1; i < p.size(); ++i) out.push_back({p[i - 1], p[i], {}, false}); return out; }
    if (draw_ == Draw::Circle) {
        const double typed = drawInput_["radius"], r = typed > 0 ? typed : distance(a, b);
        const Point c = drawInput_["edge"] != 0 ? a + (b - a) * (r / std::max(1e-9, distance(a, b))) : a;
        Sketch s;
        s.circle(c, r);
        return s.segments(1);
    }
    if (draw_ == Draw::Shape) {
        const double fillet = drawInput_["fillet"];
        if (drawInput_["kind"] == 0) return rectangleShape((a + b) * 0.5, std::abs(b.z - a.z), std::abs(b.x - a.x), fillet);
        if (drawInput_["kind"] == 1) return polygonShape(a, std::clamp(static_cast<int>(drawInput_["sides"]), 3, 200), distance(a, b), false, fillet);
        const Polyline e = ellipseShape(a, std::abs(b.z - a.z), std::abs(b.x - a.x));
        for (std::size_t i = 1; i < e.size(); ++i) out.push_back({e[i - 1], e[i], {}, false});
    }
    return out;
}
void GeometryUi::click(Point p) {
    if (!placing_.empty()) return placeDimension(p);
    if (draw_ == Draw::None) return;
    if (draw_ == Draw::Point) { report(edit(tr("Point"), [&](State& s) { s.pen().point(p); return QString(); })); return; }
    if (!clicked_.empty() && distance(clicked_.back(), p) < 1e-6) return;
    const bool closes = draw_ == Draw::Line && clicked_.size() > 2 && distance(clicked_.front(), p) < 1e-6;
    clicked_.push_back(p);
    if (closes || (draw_ != Draw::Line && clicked_.size() == 2)) finishDraw();
    else viewer_->setPreview(drawn({}));
}
void GeometryUi::finishDraw() {
    const auto lines = drawn({});
    if (lines.empty()) { if (clicked_.empty()) back(); clicked_.clear(); viewer_->setPreview({}); return; }
    const bool rapid = drawInput_["rapid"] != 0;
    const Draw now = draw_;
    const bool ellipse = now == Draw::Shape && drawInput_["kind"] == 2;
    clicked_.clear();
    viewer_->setPreview({});
    report(edit(now == Draw::Line ? tr("Line") : now == Draw::Circle ? tr("Circle") : tr("Shape"), [&](State& s) {
        if (ellipse) { s.pen().curve(toPolyline(lines, 0.01)); return QString(); }
        for (const int id : s.pen().shape(lines)) s.sketch.find(id)->rapid = rapid;
        return QString();
    }));
}

// What can be measured in the selection.
std::vector<Dimension> GeometryUi::dimensionsFor(DimKind k) const {
    const Picked p = picked();
    std::vector<Dimension> made;
    const auto add = [&](int a, int b, Point at) { made.push_back({0, k, {a, b}, at, {}, 0, 0}); };
    const auto between = [&](const Element& a, const Element& b) {
        const Point m = (a.p + b.p) * 0.5, d = b.p - a.p;
        const double l = std::max(1e-9, length(d)), off = std::clamp(l * 0.25, 4.0, 15.0);
        add(a.id, b.id, k == DimKind::Horizontal ? Point{m.z, std::max(a.p.x, b.p.x) + off} : k == DimKind::Vertical ? Point{std::max(a.p.z, b.p.z) + off, m.x} : m + Point{-d.x / l, d.z / l} * off);
    };
    switch (k) {
    case DimKind::Text: break;
    case DimKind::Aligned: case DimKind::Horizontal: case DimKind::Vertical:
        for (std::size_t i = 1; i < p.points.size(); i += manyDims_ ? 1 : 2) between(p.points[i - 1], p.points[i]);
        for (const Element& l : p.lines) if (doc_.state().sketch.trimmed(l.id)) {
            const auto ends = doc_.state().sketch.pointsOn(l.id);
            between(*doc_.state().sketch.find(ends[0]), *doc_.state().sketch.find(ends[1]));
        }
        break;
    case DimKind::FromOriginH: for (const Element& e : p.points) add(e.id, 0, {e.p.z / 2, e.p.x + 8}); break;
    case DimKind::FromOriginV: for (const Element& e : p.points) add(e.id, 0, {e.p.z + 8, e.p.x / 2}); break;
    case DimKind::Point: for (const Element& e : p.points) add(e.id, 0, e.p + Point{8, 8}); break;
    case DimKind::Radius: case DimKind::Diameter: for (const Element& e : p.circles) {
        const auto g = doc_.state().sketch.segments(e.id);
        const Point on = g.empty() || g.size() == 3 ? e.p + Point{0.7, 0.7} * e.radius : (g[0].a + g[0].b) * 0.5;
        add(e.id, 0, e.p + (on - e.p) * ((e.radius + 8) / std::max(1e-9, distance(on, e.p))));
    } break;
    case DimKind::Angle: if (p.lines.size() == 2) { const auto x = intersections(p.lines[0], p.lines[1]); if (!x.empty()) add(p.lines[0].id, p.lines[1].id, x[0] + (p.lines[0].dir() + p.lines[1].dir()) * 10); } break;
    case DimKind::AngleToH: case DimKind::AngleToV: for (const Element& e : p.lines) add(e.id, 0, e.p + Point{12, 6}); break;
    }
    return made;
}
void GeometryUi::storeDimensions(std::vector<Dimension> made) {
    report(edit(tr("Dimension"), [&](State& s) {
        int id = 0;
        for (const Dimension& d : s.dimensions) id = std::max(id, d.id);
        for (Dimension d : made) { d.id = ++id; d.group = s.activeGroup; d.plane = s.activePlane; s.dimensions.push_back(d); }
        return QString();
    }));
}
// With something selected it is measured at once. Otherwise the function stays on, and measures what is clicked.
void GeometryUi::addDimension(DimKind k) {
    const bool again = measure_ == k;
    stopMeasuring();
    if (again) return;
    if (k == DimKind::Text) {
        openForm({tr("Text"), {"P"}, false, {{Field::Text, "text", tr("Text")}}, [this](const Input& in) {
            if (in.text("text").isEmpty()) return tr("Type the text.");
            return edit(tr("Dimension"), [&](State& s) { int id = 1; for (const Dimension& d : s.dimensions) id = std::max(id, d.id + 1); s.dimensions.push_back({id, DimKind::Text, {}, in.points[0], in.text("text"), s.activeGroup, s.activePlane}); return QString(); });
        }});
        return;
    }
    if (auto made = dimensionsFor(k); !made.empty()) return storeDimensions(std::move(made));
    back();
    viewer_->clearSelection();
    measure_ = k;
    viewer_->setMulti(true);
    viewer_->setMeasuring(true);
    dimButtons_[k]->setChecked(true);
    askForMeasure();
}
void GeometryUi::askForMeasure() {
    const Picked p = picked();
    const QString t = !measure_ ? tr("Choose a function and click what to measure, or select first.")
        : !placing_.empty() ? tr("Move the mouse and click where the dimension shall stand.")
        : *measure_ == DimKind::Radius || *measure_ == DimKind::Diameter ? tr("Click a circle or an arc.")
        : *measure_ == DimKind::Angle ? (p.lines.empty() ? tr("Click the first line.") : tr("Click the second line."))
        : *measure_ == DimKind::AngleToH || *measure_ == DimKind::AngleToV ? tr("Click a line.")
        : *measure_ == DimKind::FromOriginH || *measure_ == DimKind::FromOriginV || *measure_ == DimKind::Point ? tr("Click a point.")
        : !p.lines.empty() && p.points.empty() ? tr("This line has no ends. Click two points instead.")
        : p.points.empty() ? tr("Click two points, or a line with two ends.") : tr("Click the second point.");
    dimHint_->setText(measure_ ? t + " " + tr("Right-click or Esc ends.") : t);
}
void GeometryUi::measureSelection() {
    auto made = dimensionsFor(*measure_);
    if (made.empty()) return askForMeasure();
    placing_ = {made.front()};
    placing_[0].plane = doc_.state().activePlane;
    viewer_->clearSelection();
    viewer_->setDrawing(true);
    viewer_->previewDimension(placing_[0]);
    askForMeasure();
}
void GeometryUi::placeDimension(Point p) {
    auto made = std::exchange(placing_, {});
    made[0].at = p;
    viewer_->setDrawing(false);
    viewer_->previewDimension({});
    storeDimensions(std::move(made));
    askForMeasure(); // ready for the next one
}
void GeometryUi::stopMeasuring() {
    if (!measure_) return;
    dimButtons_[*measure_]->setChecked(false);
    measure_.reset();
    placing_.clear();
    viewer_->setMeasuring(false);
    viewer_->setMulti(false);
    viewer_->setDrawing(false);
    viewer_->previewDimension({});
    viewer_->clearSelection();
    askForMeasure();
}

void GeometryUi::show(const QString& tool, Form f) { form_->setProperty("tool", tool); openForm(f); }

void GeometryUi::build() {
    using F = Field;
    std::vector<QWidget*> all;
    const std::vector<std::array<QString, 3>> buttons{
        {"point", tr("Point"), tr("Points by coordinates, angle, pattern or mouse. With two features selected: the point where they meet, and they are connected.")},
        {"line", tr("Line"), tr("Lines have no end until they are connected. With two points selected: the line through them. With circles selected: the tangent line.")},
        {"circle", tr("Circle"), tr("Circles are whole until they are connected. With points, lines or circles selected: the circle that touches them.")},
        {"shape", tr("Shape"), tr("Finished shapes: rectangle, polygon, ellipse, text, offset, gear and cam, and combining of shapes.")},
        {"curve", tr("Curve"), tr("Lines or smooth curves through points.")},
        {"corner", tr("Chamfer and fillet"), tr("Works on connected points. Select one or more of them first.")},
        {"solidgeo", tr("Geometry from solids"), tr("Takes edges, faces, holes, sections and outlines out of a model.")},
        {"connect", tr("Connect / disconnect"), tr("Connects two selected features where they meet and trims them there. A connected point is taken apart again.")},
        {"expert", tr("Geometry Expert"), tr("A table where each row is a line, an arc, a fillet or a chamfer of the shape.")}};
    for (int i = 0; i < 9; ++i) {
        const auto& [name, label, text] = buttons[static_cast<std::size_t>(i)];
        auto* b = iconButton(uiIcon(name), label + QStringLiteral(" (%1)").arg(i + 1), text, 32);
        b->setObjectName(name);
        connect(b, &QToolButton::clicked, this, [this, i] { smart(i + 1); });
        tools_[name] = [this, i] { smart(i + 1); };
        all.push_back(b);
        auto* key = new QShortcut(QKeySequence(Qt::Key_1 + i), owner_);
        key->setContext(Qt::ApplicationShortcut);
        connect(key, &QShortcut::activated, this, [this, i] { if (main_->isVisible() && !qobject_cast<QLineEdit*>(QApplication::focusWidget()) && !QApplication::activeModalWidget()) smart(i + 1); });
    }
    main_->body()->addLayout(sections({{tr("Draw"), {all[0], all[1], all[2], all[3], all[4]}}, {tr("Corners and ends"), {all[5], all[7]}}, {tr("From a model or a table"), {all[6], all[8]}}}, 9, 3));
    const QString deg = tr("Angle"), rad = tr("Radius"), noCircle = tr("Select a circle first."), noLine = tr("Select a line first.");

    sub("point", tr("Point"), {
        {"p_explicit", tr("By coordinates"), tr("A point where you say. It can also move a selected point."), [this] {
            show("p_explicit", {tr("Point"), {"P"}, false, {{F::Check, "move", tr("Move the selected point here")}}, [this](const Input& in) {
                const auto sel = picked().points;
                if (in["move"] != 0) {
                    if (sel.size() != 1) return tr("Select one point to move.");
                    const Point d = in.points[0] - sel[0].p;
                    return edit(tr("Move point"), [&](State& s) { s.sketch.apply({sel[0].id}, [d](Point q) { return q + d; }); return QString(); });
                }
                return edit(tr("Point"), [&](State& s) { s.pen().point(in.points[0]); return QString(); });
            }});
        }},
        {"p_polar", tr("By angle and distance"), tr("A point at an angle and a distance from another point."), [=, this] {
            show("p_polar", {tr("Point"), {"CP"}, false, {{F::Number, "angle", deg, 0}, {F::Number, "distance", tr("Distance"), 10}}, [this](const Input& in) {
                return edit(tr("Point"), [&](State& s) { s.pen().point(polar(in.points[0], in["angle"], in["distance"])); return QString(); });
            }});
        }},
        {"p_bolt", tr("Bolt circle"), tr("Points evenly spaced on a circle."), [=, this] {
            show("p_bolt", {tr("Bolt circle"), {"CP"}, false, {{F::Number, "diameter", tr("Diameter"), 50}, {F::Number, "count", tr("Number of points"), 4}, {F::Number, "angle", tr("Start angle"), 0}}, [this](const Input& in) {
                const int n = static_cast<int>(in["count"]);
                if (n < 1 || n > 1000 || in["diameter"] <= 0) return tr("The numbers are not valid.");
                return edit(tr("Bolt circle"), [&](State& s) { for (int i = 0; i < n; ++i) s.pen().point(polar(in.points[0], in["angle"] + 360.0 * i / n, in["diameter"] / 2)); return QString(); });
            }});
        }},
        {"p_matrix", tr("Pattern in rows"), tr("Points in rows and columns, or only around the outside."), [this] {
            show("p_matrix", {tr("Pattern in rows"), {"P"}, false, {{F::Number, "nh", tr("Number along %1").arg(h()), 3}, {F::Number, "nv", tr("Number along %1").arg(v()), 3}, {F::Number, "dh", tr("Distance along %1").arg(h()), 10}, {F::Number, "dv", tr("Distance along %1").arg(v()), 10}, {F::Check, "outline", tr("Only the outside")}}, [this](const Input& in) {
                const int a = static_cast<int>(in["nh"]), b = static_cast<int>(in["nv"]);
                if (a < 1 || b < 1 || a * b > 5000) return tr("The numbers are not valid.");
                const double dv = in["dv"] / doc_.state().vScale(); // shown along the same scale as the point
                return edit(tr("Pattern in rows"), [&](State& s) { for (int j = 0; j < b; ++j) for (int i = 0; i < a; ++i) if (in["outline"] == 0 || i == 0 || j == 0 || i == a - 1 || j == b - 1) s.pen().point(in.points[0] + Point{i * in["dh"], j * dv}); return QString(); });
            }});
        }},
        {"p_centre", tr("Centre of circles"), tr("A point in the centre of every selected circle."), [=, this] {
            const auto c = picked().circles;
            if (c.empty()) return report(noCircle);
            report(edit(tr("Point"), [&](State& s) { for (const Element& e : c) s.pen().point(e.p); return QString(); }));
        }},
        {"p_middle", tr("Middle"), tr("The point in the middle of two selected points or of trimmed lines."), [this] {
            const Picked p = picked();
            std::vector<Point> m;
            if (p.points.size() == 2) m.push_back((p.points[0].p + p.points[1].p) * 0.5);
            for (const Element& e : p.lines) if (const auto g = doc_.state().sketch.segments(e.id); g.size() == 1) m.push_back((g[0].a + g[0].b) * 0.5);
            if (m.empty()) return report(tr("Select two points or a trimmed line first."));
            report(edit(tr("Point"), [&](State& s) { for (const Point q : m) s.pen().point(q); return QString(); }));
        }},
        {"p_arc", tr("On a circle"), tr("A point on the selected circle at an angle."), [=, this] {
            show("p_arc", {tr("Point on a circle"), {}, false, {{F::Number, "angle", deg, 0}}, [=, this](const Input& in) {
                const auto c = picked().circles;
                if (c.empty()) return noCircle;
                return edit(tr("Point"), [&](State& s) { for (const Element& e : c) s.pen().point(polar(e.p, in["angle"], e.radius)); return QString(); });
            }});
        }},
        {"p_cross", tr("Where features meet"), tr("The point where two selected features meet. They are connected there when both are free."), [this] {
            const auto f = picked().features;
            if (f.size() != 2) return report(tr("Select two features first."));
            const auto pts = intersections(f[0], f[1]);
            if (pts.empty()) return report(tr("The features do not meet."));
            std::vector<Element> a;
            for (const Point p : pts) a.push_back(asPoint(p));
            choose(tr("Where do the features meet?"), a, true, [this, f, pts](const std::vector<int>& i) {
                report(edit(tr("Point"), [&](State& s) {
                    std::vector<Point> at;
                    for (const int k : i) at.push_back(pts[static_cast<std::size_t>(k)]);
                    // A connector when possible, otherwise a plain point.
                    if (s.sketch.pointsOn(f[0].id).size() + at.size() <= 2 && s.sketch.pointsOn(f[1].id).size() + at.size() <= 2 && s.sketch.connect({f[0].id, f[1].id}, at).result == Connection::Done) return QString();
                    for (const Point p : at) s.pen().point(p);
                    return QString();
                }));
            });
        }},
        {"mouse_point", tr("With the mouse"), tr("Places points on a grid with the mouse."), [this] {
            show("mouse_point", {tr("Points with the mouse"), {"P"}, false, {{F::Number, "grid", tr("Grid"), 1}}, [this](const Input& in) { viewer_->setSnap(in["grid"]); if (draw_ == Draw::None) startDraw(Draw::Point); click(in.points[0]); return QString(); }});
            viewer_->setSnap(1);
            startDraw(Draw::Point);
        }},
    });
    sub("line", tr("Line"), {
        {"l_two", tr("Through two points"), tr("A line through two points."), [this] {
            show("l_two", {tr("Line through two points"), {"P", "P"}, false, {}, [this](const Input& in) {
                if (distance(in.points[0], in.points[1]) < 1e-7) return tr("The points are the same.");
                return edit(tr("Line"), [&](State& s) { s.pen().line(in.points[0], in.points[1]); return QString(); });
            }});
        }},
        {"l_angle", tr("Point and angle"), tr("A line through a point at an angle."), [=, this] {
            show("l_angle", {tr("Line"), {"P"}, true, {{F::Number, "angle", deg, 0}}, [this](const Input& in) {
                return edit(tr("Line"), [&](State& s) { for (const Point p : in.points) s.pen().line(p, radians(in["angle"])); return QString(); });
            }});
        }},
        {"l_tangent", tr("Angle and tangent to a circle"), tr("The two lines at an angle that touch the selected circle."), [=, this] {
            show("l_tangent", {tr("Line"), {}, false, {{F::Number, "angle", deg, 0}}, [=, this](const Input& in) {
                const auto c = picked().circles;
                if (c.size() != 1) return noCircle;
                std::vector<Element> a;
                for (const double side : {90.0, -90.0}) a.push_back(asLine({polar(c[0].p, in["angle"] + side, c[0].radius), radians(in["angle"]), {}, {}}));
                choose(tr("Which tangent line?"), a, true, [this, a](const std::vector<int>& i) { report(edit(tr("Line"), [&](State& s) { for (const int k : i) s.pen().line(a[static_cast<std::size_t>(k)].p, a[static_cast<std::size_t>(k)].angle); return QString(); })); });
                return QString();
            }});
        }},
        {"l_parallel", tr("Parallel"), tr("Two lines parallel to the selected line, one on each side."), [=, this] {
            show("l_parallel", {tr("Parallel lines"), {}, false, {{F::Number, "distance", tr("Distance"), 10}}, [=, this](const Input& in) {
                const auto l = picked().lines;
                if (l.empty()) return noLine;
                return edit(tr("Line"), [&](State& s) { for (const Element& e : l) for (const double side : {1.0, -1.0}) s.pen().line(e.p + Point{-e.dir().x, e.dir().z} * (side * in["distance"]), e.angle); return QString(); });
            }});
        }},
        {"l_normal", tr("At a right angle"), tr("A line through a point, at a right angle to the selected line."), [=, this] {
            show("l_normal", {tr("Line at a right angle"), {"P"}, true, {}, [=, this](const Input& in) {
                const auto l = picked().lines;
                if (l.size() != 1) return noLine;
                return edit(tr("Line"), [&](State& s) { for (const Point p : in.points) s.pen().line(p, l[0].angle + kPi / 2); return QString(); });
            }});
        }},
        {"l_axis", tr("Along an axis"), tr("A horizontal or vertical line at a distance from the origin."), [this] {
            const double k = doc_.state().vScale();
            show("l_axis", {tr("Line along an axis"), {}, false, {{F::Choice, "way", tr("Direction"), 0, {tr("Horizontal, at %1").arg(v()), tr("Vertical, at %1").arg(h())}}, {F::Number, "at", tr("Position"), 0}}, [this, k](const Input& in) {
                return edit(tr("Line"), [&](State& s) { if (in["way"] == 0) s.pen().line(Point{0, in["at"] / k}, 0.0); else s.pen().line(Point{in["at"], 0}, kPi / 2); return QString(); });
            }});
        }},
        {"mouse_line", tr("With the mouse"), tr("Connected lines from click to click."), [this] {
            drawInput_ = {};
            show("mouse_line", {tr("Lines with the mouse"), {"P"}, false, {{F::Number, "grid", tr("Grid"), 1}, {F::Check, "rapid", tr("Rapid")}}, [this](const Input& in) { viewer_->setSnap(in["grid"]); drawInput_ = in; if (draw_ == Draw::None) startDraw(Draw::Line); if (!in.last || clicked_.empty() || form_->point(0) != typedLast_) click(in.points[0]); typedLast_ = form_->point(0); return QString(); }, tr("Click in the workspace, or type a position and press Shift+Enter.")});
            typedLast_ = form_->point(0);
            viewer_->setSnap(1);
            startDraw(Draw::Line);
        }},
    });
    sub("circle", tr("Circle"), {
        {"c_centre", tr("Radius and centre"), tr("Circles with this radius around one or more points."), [=, this] {
            show("c_centre", {tr("Circle"), {"CP"}, true, {{F::Number, "radius", rad, 10}}, [this](const Input& in) {
                if (in["radius"] <= 0) return tr("The radius must be positive.");
                return edit(tr("Circle"), [&](State& s) { for (const Point p : in.points) s.pen().circle(p, in["radius"]); return QString(); });
            }});
        }},
        {"c_edge", tr("Centre and a point on the circle"), tr("The first point is the centre, the second lies on the circle."), [this] {
            show("c_edge", {tr("Circle"), {"CP", "P"}, false, {}, [this](const Input& in) {
                const double r = distance(in.points[0], in.points[1]);
                if (r < 1e-6) return tr("The points are the same.");
                return edit(tr("Circle"), [&](State& s) { s.pen().circle(in.points[0], r); return QString(); });
            }});
        }},
        {"c_two", tr("Radius and two points"), tr("The circles with this radius through two points."), [=, this] {
            show("c_two", {tr("Circle through two points"), {"P", "P"}, false, {{F::Number, "radius", rad, 10}}, [this](const Input& in) {
                std::vector<Element> a;
                for (const CircleAnswer& c : tangentCircles(asPoint(in.points[0]), asPoint(in.points[1]), in["radius"])) a.push_back(asCircle(c));
                if (a.empty()) return tr("The radius is too small for these points.");
                choose(tr("Which circle?"), a, true, [this, a](const std::vector<int>& i) { report(edit(tr("Circle"), [&](State& s) { for (const int k : i) s.pen().circle(a[static_cast<std::size_t>(k)].p, a[static_cast<std::size_t>(k)].radius); return QString(); })); });
                return QString();
            }});
        }},
        {"c_touch", tr("Radius and two features"), tr("The circles with this radius that touch two selected points, lines or circles."), [=, this] {
            show("c_touch", {tr("Circle touching two features"), {}, false, {{F::Number, "radius", rad, 10}}, [this](const Input& in) {
                if (in["radius"] <= 0) return tr("The radius must be positive.");
                std::vector<Element> f;
                for (const int id : viewer_->selection().geometry) f.push_back(*doc_.state().sketch.find(id));
                if (f.size() != 2) return tr("Select two features first.");
                std::vector<Element> a;
                for (const CircleAnswer& c : tangentCircles(f[0], f[1], in["radius"])) a.push_back(asCircle(c));
                if (a.empty()) return tr("There is no solution for this selection.");
                choose(tr("Which circle?"), a, true, [this, a](const std::vector<int>& i) { report(edit(tr("Circle"), [&](State& s) { for (const int k : i) s.pen().circle(a[static_cast<std::size_t>(k)].p, a[static_cast<std::size_t>(k)].radius); return QString(); })); });
                return QString();
            }});
        }},
        {"c_three", tr("Three features"), tr("The circles that touch three selected points, lines or circles."), [this] {
            std::vector<Element> f;
            for (const int id : viewer_->selection().geometry) f.push_back(*doc_.state().sketch.find(id));
            if (f.size() != 3) return report(tr("Select three points, lines or circles first."));
            std::vector<Element> a;
            for (const CircleAnswer& c : tangentCircles(f[0], f[1], f[2])) a.push_back(asCircle(c));
            choose(tr("Which circle?"), a, true, [this, a](const std::vector<int>& i) { report(edit(tr("Circle"), [&](State& s) { for (const int k : i) s.pen().circle(a[static_cast<std::size_t>(k)].p, a[static_cast<std::size_t>(k)].radius); return QString(); })); });
        }},
        {"mouse_circle", tr("With the mouse"), tr("Click the centre or the edge, move, and click again."), [this] {
            drawInput_ = {};
            show("mouse_circle", {tr("Circles with the mouse"), {}, false, {{F::Number, "grid", tr("Grid"), 1}, {F::Number, "radius", tr("Radius (0 = with the mouse)"), 0}, {F::Check, "edge", tr("The first click is on the edge")}}, [this](const Input& in) { viewer_->setSnap(in["grid"]); drawInput_ = in; startDraw(Draw::Circle); return QString(); }});
            viewer_->setSnap(1);
            startDraw(Draw::Circle);
        }},
    });
    sub("shape", tr("Shape"), {
        {"s_text", tr("Text"), tr("The outline of letters in any font on the computer."), [=, this] {
            show("s_text", {tr("Text"), {"P"}, false, {{F::Text, "text", tr("Text")}, {F::Choice, "font", tr("Font"), 0, QFontDatabase::families(), QApplication::font().family()}, {F::Number, "height", tr("Height"), 10}, {F::Number, "angle", deg, 0}}, [this](const Input& in) {
                if (in.text("text").isEmpty() || in["height"] <= 0) return tr("Type the text.");
                QFont font(in.text("font"));
                font.setPixelSize(200);
                QPainterPath path;
                path.addText(0, 0, font, in.text("text"));
                const double k = in["height"] / QFontMetricsF(font).capHeight(), c = std::cos(radians(in["angle"])), w = std::sin(radians(in["angle"]));
                const auto polygons = path.toSubpathPolygons();
                if (polygons.isEmpty()) return tr("The font has no outline for this text.");
                return edit(tr("Text"), [&](State& s) {
                    for (const QPolygonF& p : polygons) {
                        Polyline l;
                        for (const QPointF& q : p) { const double x = q.x() * k, y = -q.y() * k; l.push_back(in.points[0] + Point{x * c - y * w, x * w + y * c}); }
                        if (distance(l.front(), l.back()) > 1e-9) l.push_back(l.front());
                        s.pen().curve(l);
                    }
                    return QString();
                });
            }});
        }},
        {"s_offset", tr("Offset"), tr("Two copies of the selected shape, one on each side of it."), [this] {
            show("s_offset", {tr("Offset"), {}, false, {{F::Number, "distance", tr("Distance"), 2}, {F::Check, "square", tr("Square outside corners")}}, [this](const Input& in) {
                const auto sh = shapes();
                if (sh.empty()) return tr("Select a shape first.");
                return edit(tr("Offset"), [&](State& s) {
                    for (const OrderedShape& o : sh) { const auto r = offsetShape(o.profile(), in["distance"], in["square"] != 0); if (!r) return coreText(r.error()); for (const Profile& p : *r) s.pen().shape(p, o.closed); }
                    return QString();
                });
            }});
        }},
        {"s_rectangle", tr("Rectangle"), tr("A rectangle placed by one of nine points."), [this] {
            show("s_rectangle", {tr("Rectangle"), {"P"}, false, {{F::Number, "h", tr("Length along %1").arg(h()), 40}, {F::Number, "v", doc_.state().lathe() ? tr("Height along X (radius)") : tr("Height along V"), 20}, {F::Number, "fillet", tr("Fillet radius"), 0},
                {F::Choice, "place", tr("The point is"), 4, {tr("Top left"), tr("Top middle"), tr("Top right"), tr("Middle left"), tr("Centre"), tr("Middle right"), tr("Bottom left"), tr("Bottom middle"), tr("Bottom right")}}}, [this](const Input& in) {
                const int p = static_cast<int>(in["place"]);
                const Point c = in.points[0] + Point{(1 - p % 3) * in["h"] / 2, (p / 3 - 1) * in["v"] / 2};
                if (in["h"] <= 0 || in["v"] <= 0) return tr("The sides must be positive.");
                const Profile r = rectangleShape(c, in["h"], in["v"], in["fillet"]);
                if (r.empty()) return tr("The radius is too large for this corner.");
                return edit(tr("Rectangle"), [&](State& s) { s.pen().shape(r); return QString(); });
            }});
        }},
        {"s_polygon", tr("Polygon"), tr("A regular polygon, measured to the flats or to the corners."), [this] {
            show("s_polygon", {tr("Polygon"), {"CP"}, false, {{F::Number, "sides", tr("Number of sides"), 6}, {F::Number, "distance", tr("Distance from the centre"), 10}, {F::Choice, "to", tr("Measured to"), 0, {tr("The flat"), tr("The corner")}}, {F::Number, "fillet", tr("Fillet radius"), 0}}, [this](const Input& in) {
                const int n = static_cast<int>(in["sides"]);
                if (n < 3 || n > 500 || in["distance"] <= 0) return tr("The numbers are not valid.");
                const Profile r = polygonShape(in.points[0], n, in["distance"], in["to"] == 0, in["fillet"]);
                if (r.empty()) return tr("The radius is too large for this corner.");
                return edit(tr("Polygon"), [&](State& s) { s.pen().shape(r); return QString(); });
            }});
        }},
        {"s_ellipse", tr("Ellipse"), tr("An ellipse from its two radii."), [this] {
            show("s_ellipse", {tr("Ellipse"), {"CP"}, false, {{F::Number, "h", tr("Radius along %1").arg(h()), 20}, {F::Number, "v", tr("Radius across"), 10}}, [this](const Input& in) {
                if (in["h"] <= 0 || in["v"] <= 0) return tr("The radius must be positive.");
                return edit(tr("Ellipse"), [&](State& s) { s.pen().curve(ellipseShape(in.points[0], in["h"], in["v"])); return QString(); });
            }});
        }},
        {"s_gear", tr("Gear"), tr("Teeth with involute sides."), [this] {
            show("s_gear", {tr("Gear"), {"CP"}, false, {{F::Number, "pitch", tr("Pitch diameter"), 50}, {F::Number, "teeth", tr("Number of teeth"), 25}, {F::Number, "pressure", tr("Pressure angle"), 20}, {F::Number, "add", tr("Addendum"), 2}, {F::Number, "ded", tr("Dedendum"), 2.5}, {F::Number, "root", tr("Root fillet"), 0.5}, {F::Number, "tip", tr("Tip fillet"), 0},
                {F::Number, "width", tr("Tooth width (0 = half the pitch)"), 0}, {F::Check, "inside", tr("Inside gear")}, {F::Check, "one", tr("Only one tooth")}}, [this](const Input& in) {
                Gear g{in["pressure"], in["pitch"], static_cast<int>(in["teeth"]), in["add"], in["ded"], in["tip"], in["root"], in["width"], in["inside"] != 0};
                const auto t = gearTooth(g, 0.002);
                if (!t) return coreText(t.error());
                Polyline teeth;
                const int n = in["one"] != 0 ? 1 : g.teeth;
                // Clockwise from the top, so each tooth starts where the last one ended.
                for (int i = 0; i < n; ++i) { const double a = -2 * kPi * i / g.teeth; for (const Point p : *t) { const Point q = in.points[0] + Point{p.z * std::cos(a) - p.x * std::sin(a), p.z * std::sin(a) + p.x * std::cos(a)}; if (teeth.empty() || distance(teeth.back(), q) > 1e-6) teeth.push_back(q); } }
                if (n > 1) teeth.back() = teeth.front();
                return edit(tr("Gear"), [&](State& s) { s.pen().curve(teeth); return QString(); });
            }});
        }},
        {"s_cam", tr("Cam"), tr("A rise or fall between two radii with a chosen motion."), [this] {
            show("s_cam", {tr("Cam"), {"CP"}, false, {{F::Choice, "motion", tr("Motion"), 0, {tr("Uniform velocity"), tr("Harmonic"), tr("Cycloid"), tr("Modified sine")}}, {F::Number, "r0", tr("Start radius"), 20}, {F::Number, "r1", tr("End radius"), 30}, {F::Number, "a0", tr("Start angle"), 0}, {F::Number, "a1", tr("End angle"), 180}, {F::Check, "cw", tr("Clockwise")}}, [this](const Input& in) {
                if (in["r0"] <= 0 || in["r1"] <= 0) return tr("The radius must be positive.");
                Polyline p = camShape(static_cast<CamMotion>(static_cast<int>(in["motion"])), in["r0"], in["r1"], in["a0"], in["a1"], in["cw"] != 0, 0.002);
                for (Point& q : p) q = q + in.points[0];
                return edit(tr("Cam"), [&](State& s) { s.pen().curve(p); return QString(); });
            }});
        }},
        {"s_combine", tr("Combine or trim shapes"), tr("Union, difference and overlap of closed shapes, and cutting of shapes by each other. The shape selected first is the one that is kept or cut."), [this] {
            show("s_combine", {tr("Combine or trim shapes"), {}, false, {{F::Choice, "how", tr("Method"), 0, {tr("Union"), tr("Subtract the others from the first"), tr("Overlap"), tr("Keep the part inside the last"), tr("Keep the part outside the last"), tr("Divide at every crossing")}}, {F::Check, "keep", tr("Keep the originals")}}, [this](const Input& in) {
                const auto sh = shapes();
                if (sh.size() < 2) return tr("Select two or more shapes.");
                const int how = static_cast<int>(in["how"]);
                std::vector<Profile> p, made;
                for (const OrderedShape& o : sh) p.push_back(o.profile());
                if (how < 3) { auto r = combineShapes(p, static_cast<Combine>(how)); if (!r) return coreText(r.error()); made = std::move(*r); }
                else if (how < 5) { if (!sh.back().closed) return tr("The last shape must be closed."); for (std::size_t i = 0; i + 1 < p.size(); ++i) { const auto r = trimShape(p[i], p.back(), how == 3); made.insert(made.end(), r.begin(), r.end()); } }
                else made = sliceShapes(p);
                if (made.empty()) return tr("Nothing is left of the shapes.");
                return edit(tr("Combine shapes"), [&](State& s) {
                    if (in["keep"] == 0) for (std::size_t i = 0; i < sh.size(); ++i) if (how < 3 || how == 5 || i + 1 < sh.size()) s.sketch.erase(sh[i].features);
                    for (const Profile& q : made) s.pen().shape(q);
                    return QString();
                });
            }});
        }},
        {"mouse_shape", tr("With the mouse"), tr("Click, move and click again to draw a rectangle, polygon or ellipse."), [this] {
            const Form f{tr("Shapes with the mouse"), {}, false, {{F::Choice, "kind", tr("Shape"), 0, {tr("Rectangle"), tr("Polygon"), tr("Ellipse")}}, {F::Number, "sides", tr("Number of sides"), 6}, {F::Number, "fillet", tr("Fillet radius"), 0}, {F::Number, "grid", tr("Grid"), 1}}, [this](const Input& in) { viewer_->setSnap(in["grid"]); drawInput_ = in; startDraw(Draw::Shape); return QString(); }};
            show("mouse_shape", f);
            form_->apply(true);
        }},
    });
    const auto fromPoints = [this](const QString& title, int how) {
        std::vector<Field> f;
        if (how < 2) f.push_back({F::Number, "tolerance", tr("Tolerance (0 = through every point)"), 0});
        if (how == 1) f.push_back({F::Choice, "blend", tr("Blending"), 0, {tr("Chord length"), tr("Uniform"), "Foley", tr("Centripetal")}});
        if (how < 2) f.push_back({F::Check, "closed", tr("Close the shape")});
        show(how == 0 ? "b_line" : how == 1 ? "b_curve" : "b_control", {title, {}, false, f, [=, this](const Input& in) {
            Polyline p;
            for (const Element& e : picked().points) p.push_back(e.p);
            if (p.size() < 2) return tr("Select the points in the order the curve should follow.");
            const Polyline c = how == 0 ? lineFit(p, in["tolerance"], in["closed"] != 0) : how == 1 ? curveFit(p, in["tolerance"], in["closed"] != 0, static_cast<Blending>(static_cast<int>(in["blend"]))) : controlCurve(p);
            return edit(title, [&](State& s) {
                if (how > 0) { s.pen().curve(c); return QString(); }
                Profile q;
                for (std::size_t i = 1; i < c.size(); ++i) q.push_back({c[i - 1], c[i], {}, false});
                s.pen().shape(q);
                return QString();
            });
        }, tr("Click the points in order.")});
    };
    sub("curve", tr("Curve"), {
        {"b_line", tr("Lines through points"), tr("Straight lines from point to point. With a tolerance, points that make no difference are left out."), [=, this] { fromPoints(tr("Lines through points"), 0); }},
        {"b_curve", tr("Curve through points"), tr("A smooth curve through the selected points."), [=, this] { fromPoints(tr("Curve through points"), 1); }},
        {"b_control", tr("Curve from control points"), tr("The points pull the curve towards them; only the first and last lie on it."), [=, this] { fromPoints(tr("Curve from control points"), 2); }},
        {"b_segment", tr("Curve to lines"), tr("Replaces the selected curves with lines within a tolerance, so they can be edited."), [this] {
            show("b_segment", {tr("Curve to lines"), {}, false, {{F::Number, "tolerance", tr("Tolerance"), 0.01}}, [this](const Input& in) {
                const auto c = picked().curves;
                if (c.empty()) return tr("Select a curve first.");
                return edit(tr("Curve to lines"), [&](State& s) {
                    for (const Element& e : c) {
                        const Polyline l = lineFit(e.curve, std::max(1e-4, in["tolerance"]), false);
                        Profile q;
                        for (std::size_t i = 1; i < l.size(); ++i) q.push_back({l[i - 1], l[i], {}, false});
                        s.sketch.erase({e.id});
                        s.pen().shape(q);
                    }
                    return QString();
                });
            }});
        }},
    });
    const auto cornerForm = [this](const QString& tool, const QString& title, const QString& label, int how) {
        show(tool, {title, {}, false, {{F::Number, "size", label, 1}}, [=, this](const Input& in) {
            const auto p = picked().points;
            if (p.empty()) return tr("Select one or more connected points first.");
            return edit(title, [&](State& s) {
                for (const Element& e : p) {
                    const auto r = how == 0 ? s.sketch.fillet(e.id, in["size"]) : s.sketch.chamfer(e.id, in["size"], static_cast<ChamferBy>(how - 1));
                    if (!r) return coreText(r.error());
                }
                return QString();
            });
        }});
    };
    sub("corner", tr("Chamfer and fillet"), {
        {"f_fillet", tr("Fillet"), tr("A rounded corner between two connected features."), [=, this] { cornerForm("f_fillet", tr("Fillet"), tr("Radius"), 0); }},
        {"f_side", tr("Chamfer by its side"), tr("How far the chamfer goes along each line."), [=, this] { cornerForm("f_side", tr("Chamfer"), tr("Side"), 1); }},
        {"f_depth", tr("Chamfer by its depth"), tr("How deep the chamfer goes into the corner."), [=, this] { cornerForm("f_depth", tr("Chamfer"), tr("Depth"), 2); }},
        {"f_length", tr("Chamfer by its length"), tr("The length of the chamfer itself."), [=, this] { cornerForm("f_length", tr("Chamfer"), tr("Length"), 3); }},
    });
    sub("solidgeo", tr("Geometry from solids"), {
        {"g_extract", tr("Faces, edges and points"), tr("Copies what is selected on the model into the current coordinate system. Choose what a click selects in the bar over the workspace."), [this] { take(Take::Picked); }},
        {"g_holes", tr("Holes"), tr("A circle and a centre point for every hole along the depth axis."), [this] { take(Take::Holes); }},
        {"g_section", tr("Section"), tr("The outline where the plane of the coordinate system cuts the model."), [this] { take(Take::Section); }},
        {"g_spun", tr("Turned outline"), tr("The outline of the model spun around the horizontal axis."), [this] { take(Take::Spun); }},
        {"g_outline", tr("Outline"), tr("The outside of the model, seen straight at the coordinate system."), [this] { take(Take::Outline); }},
    });

    const std::vector<std::tuple<QString, QString, DimKind>> kinds{
        {"dim_text", tr("Text"), DimKind::Text}, {"dim_aligned", tr("Along the points"), DimKind::Aligned}, {"dim_h", tr("Horizontal"), DimKind::Horizontal}, {"dim_v", tr("Vertical"), DimKind::Vertical},
        {"dim_oh", tr("Horizontal from the origin"), DimKind::FromOriginH}, {"dim_ov", tr("Vertical from the origin"), DimKind::FromOriginV}, {"dim_point", tr("Coordinates of a point"), DimKind::Point}, {"dim_angle", tr("Angle between lines"), DimKind::Angle},
        {"dim_radius", tr("Radius"), DimKind::Radius}, {"dim_diameter", tr("Diameter"), DimKind::Diameter}, {"dim_ah", tr("Angle to the horizontal axis"), DimKind::AngleToH}, {"dim_av", tr("Angle to the vertical axis"), DimKind::AngleToV}};
    std::map<QString, QWidget*> made;
    for (const auto& [name, label, kind] : kinds) {
        auto* b = iconButton(uiIcon(name), label, tr("Click the function and then what to measure, or select first. Drag the text to move it, or onto the trash to delete it."));
        b->setCheckable(true);
        dimButtons_[kind] = b;
        connect(b, &QToolButton::clicked, this, [this, b, kind] { b->setChecked(false); addDimension(kind); });
        tools_[name] = [this, kind] { addDimension(kind); };
        made[name] = b;
    }
    dims_->body()->addLayout(sections({{tr("Between points"), {made["dim_h"], made["dim_v"], made["dim_aligned"]}}, {tr("From the origin"), {made["dim_oh"], made["dim_ov"], made["dim_point"]}},
                                       {tr("Circles and text"), {made["dim_radius"], made["dim_diameter"], made["dim_text"]}}, {tr("Angles"), {made["dim_angle"], made["dim_ah"], made["dim_av"]}}}, 3, 2));
    auto* many = new QCheckBox(tr("From point to point through the whole selection"));
    connect(many, &QCheckBox::toggled, this, [this](bool on) { manyDims_ = on; });
    dims_->body()->addWidget(many);
    dimHint_ = new QLabel;
    dimHint_->setWordWrap(true);
    dimHint_->setMinimumHeight(2 * dimHint_->fontMetrics().lineSpacing());
    dims_->body()->addWidget(dimHint_);
    askForMeasure();
}

// ---- Geometry Expert ------------------------------------------------------------
namespace { enum Column { cType, cRef, cEpH, cEpV, cAngle, cLength, cLpH, cLpV, cCount }; }

ExpertPalette::ExpertPalette(Document& doc, Viewer* viewer, QWidget* owner) : Palette(tr("Geometry Expert"), owner, true), doc_(doc), viewer_(viewer) {
    place({330, 480});
    auto* bar = new QHBoxLayout;
    const std::vector<std::pair<QString, QString>> kinds{{"line", tr("Line")}, {"f_side", tr("Chamfer")}, {"f_fillet", tr("Fillet")}, {"redo", tr("Clockwise arc")}, {"undo", tr("Counter-clockwise arc")}, {"s_rectangle", tr("Close the shape")}};
    for (int i = 0; i < 6; ++i) {
        const auto& [icon, name] = kinds[static_cast<std::size_t>(i)];
        auto* b = iconButton(uiIcon(icon), name + QStringLiteral(" (Alt+%1)").arg(i + 1), tr("Sets what the current row of the table is."), 24);
        b->setCheckable(true);
        connect(b, &QToolButton::clicked, this, [this, i] { setType(table_->currentRow(), static_cast<RowType>(i)); });
        auto* key = new QShortcut(QKeySequence(Qt::ALT | static_cast<Qt::Key>(Qt::Key_1 + i)), this);
        connect(key, &QShortcut::activated, this, [this, i] { setType(table_->currentRow(), static_cast<RowType>(i)); });
        types_.push_back(b);
        bar->addWidget(b);
    }
    bar->addStretch(1);
    const auto button = [&](const QString& t, const QKeySequence& tip, auto f) { auto* b = new QPushButton(t); b->setToolTip(tip.toString()); b->setShortcut(tip); b->setFocusPolicy(Qt::NoFocus); connect(b, &QPushButton::clicked, this, f); bar->addWidget(b); return b; };
    button(tr("Insert row"), QKeySequence(Qt::Key_Insert), [this] { const int r = std::max(0, table_->currentRow()); rows_.insert(rows_.begin() + r, ExpertRow{}); order_.insert(order_.begin() + r, std::vector<int>{}); fill(); solve(); });
    button(tr("Delete row"), QKeySequence("Alt+K"), [this] { const int r = table_->currentRow(); if (r < 0 || rows_.size() < 2) return; rows_.erase(rows_.begin() + r); order_.erase(order_.begin() + r); fill(); solve(); });
    button(tr("Create the shape"), QKeySequence("Ctrl+Return"), [this] { finish(); });
    body()->addLayout(bar);
    table_ = new QTableWidget(0, cCount);
    table_->verticalHeader()->hide();
    table_->setMinimumSize(690, 220);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::AllEditTriggers);
    table_->installEventFilter(this);
    for (int c = 0; c < cCount; ++c) table_->setColumnWidth(c, c == cType ? 34 : c == cRef ? 40 : c == cCount - 1 || c == cCount - 2 ? 112 : 78);
    connect(table_, &QTableWidget::cellChanged, this, [this](int r, int c) { if (!filling_) edited(r, c); });
    connect(table_, &QTableWidget::currentCellChanged, this, [this](int r) { if (r >= 0 && r < static_cast<int>(rows_.size())) for (int i = 0; i < 6; ++i) types_[static_cast<std::size_t>(i)]->setChecked(static_cast<int>(rows_[static_cast<std::size_t>(r)].type) == i); headAngle(); if (!filling_) solve(); }); // the table has other rows than rows_ while it is being filled
    body()->addWidget(table_, 1);
    prompt_ = new QLabel;
    prompt_->setMinimumHeight(20);
    body()->addWidget(prompt_);
    connect(this, &Palette::closed, this, [this] { viewer_->setPreview({}); emit settled(); });
}
void ExpertPalette::headings() {
    const bool lathe = doc_.state().lathe();
    const QString h = lathe ? "Z" : "H", v = !lathe ? "V" : doc_.state().setup.diameters ? "X⌀" : "X R";
    table_->setHorizontalHeaderLabels({"", tr("Ref"), tr("End ") + h, tr("End ") + v, {}, tr("Length"), tr("Point/centre ") + h, tr("Point/centre ") + v});
    table_->horizontalHeader()->setStretchLastSection(true);
    headAngle();
}
// The fifth column is an angle for a line and a radius for what is round.
void ExpertPalette::headAngle() {
    const int r = table_->currentRow();
    const RowType t = r >= 0 && r < static_cast<int>(rows_.size()) ? rows_[static_cast<std::size_t>(r)].type : RowType::Close;
    if (auto* i = table_->horizontalHeaderItem(cAngle)) i->setText(t == RowType::Line ? tr("Angle") : t == RowType::Cw || t == RowType::Ccw || t == RowType::Fillet ? tr("Radius") : tr("Angle/R"));
}
void ExpertPalette::begin() {
    headings();
    if (!isVisible()) { rows_ = {ExpertRow{}}; order_ = {{}}; loaded_.clear(); }
    fill();
    open();
    activateWindow();
    table_->setCurrentCell(static_cast<int>(rows_.size()) - 1, cEpH);
    table_->setFocus();
    solve();
}
void ExpertPalette::load(int f) {
    const Sketch& all = doc_.state().sketch;
    const OrderedShape s = all.connected(f);
    const Element* e = all.find(f);
    if (!e || std::ranges::any_of(s.features, [&](int id) { return all.find(id)->kind == Kind::Curve || all.segments(id).empty(); })) { prompt_->setText(tr("Only connected lines and arcs can be changed here.")); return; }
    auto rows = toExpert(s);
    if (rows.empty()) return;
    rows_ = std::move(rows);
    order_.assign(rows_.size(), {});
    loaded_ = s.features;
    air_ = std::ranges::all_of(s.features, [&](int id) { return all.find(id)->air; });
    rapid_ = std::ranges::all_of(s.features, [&](int id) { return all.find(id)->rapid; });
    // The numbers are in the coordinate system of the shape.
    if (const int plane = e->plane, group = e->group; plane != doc_.state().activePlane || group != doc_.state().activeGroup) doc_.edit(tr("Current coordinate system"), [=](State& n) { n.activePlane = plane; n.activeGroup = group; });
    headings();
    fill();
    solve();
}
void ExpertPalette::setRow(int r, const ExpertRow& v) {
    while (static_cast<int>(rows_.size()) <= r) { rows_.emplace_back(); order_.emplace_back(); }
    rows_[static_cast<std::size_t>(r)] = v;
    fill();
    solve();
}
void ExpertPalette::pick(int r, int answer) {
    const ExpertResult now = solveExpert(rows_); // the rows may have changed since the question was asked
    if (!now.askRow || static_cast<int>(*now.askRow) != r || answer < 0 || answer >= static_cast<int>(now.choices.size())) return;
    ExpertRow& row = rows_[static_cast<std::size_t>(r)];
    (now.askCentre ? row.pickCentre : row.pick) = answer;
    solve();
}
void ExpertPalette::fill() {
    filling_ = true;
    const double k = doc_.state().vScale();
    static const std::array<const char*, 6> icons{"line", "f_side", "f_fillet", "arc_cw", "arc_ccw", "s_rectangle"};
    const int row = table_->currentRow(), column = table_->currentColumn();
    table_->setRowCount(static_cast<int>(rows_.size()));
    for (int r = 0; r < table_->rowCount(); ++r) {
        const ExpertRow& e = rows_[static_cast<std::size_t>(r)];
        const auto put = [&](int c, const std::optional<double>& v, bool enabled) {
            auto* i = new QTableWidgetItem(v ? c == cAngle ? num(*v, 4) : inches() ? num(*v / 25.4, 6) : num(*v, 4) : QString());
            i->setFlags(enabled ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable : Qt::ItemIsSelectable);
            if (!enabled) i->setBackground(theme().window);
            table_->setItem(r, c, i);
        };
        const bool line = e.type == RowType::Line, arc = e.type == RowType::Cw || e.type == RowType::Ccw;
        auto* t = new QTableWidgetItem;
        t->setIcon(uiIcon(icons[static_cast<std::size_t>(e.type)]));
        t->setFlags(Qt::ItemIsEnabled);
        table_->setItem(r, cType, t);
        put(cRef, {}, false);
        table_->item(r, cRef)->setText((arc || e.type == RowType::Fillet ? "C" : e.type == RowType::Close ? "" : "L") + (e.type == RowType::Close ? QString() : QString::number(r + 1)));
        if (r == 0 && line && !e.angle && !e.length && !e.lpH && !e.lpV) table_->item(r, cRef)->setText(tr("Start")); // only the point that the shape starts in
        put(cEpH, e.epH, line || arc);
        put(cEpV, e.epV ? std::optional(*e.epV * k) : std::nullopt, line || arc);
        put(cAngle, e.angle, line || arc || e.type == RowType::Fillet);
        put(cLength, e.length, line || e.type == RowType::Chamfer);
        put(cLpH, e.lpH, line || arc);
        put(cLpV, e.lpV ? std::optional(*e.lpV * k) : std::nullopt, line || arc);
    }
    if (row >= 0) table_->setCurrentCell(std::min(row, table_->rowCount() - 1), column);
    headAngle(); // the row that is chosen can be of another kind now
    filling_ = false;
}
void ExpertPalette::setType(int r, RowType t) {
    if (r < 0) return;
    ExpertRow n;
    n.type = t;
    rows_[static_cast<std::size_t>(r)] = n;
    order_[static_cast<std::size_t>(r)].clear();
    fill();
    table_->setCurrentCell(r, t == RowType::Chamfer ? cLength : t == RowType::Close ? cType : cAngle);
    for (int i = 0; i < 6; ++i) types_[static_cast<std::size_t>(i)]->setChecked(static_cast<int>(t) == i);
    solve();
}
void ExpertPalette::edited(int r, int c) {
    ExpertRow& e = rows_[static_cast<std::size_t>(r)];
    const QString t = table_->item(r, c)->text().trimmed();
    const auto typed = sumOf(t);
    const bool ok = typed.has_value();
    double v = typed.value_or(0);
    if (!t.isEmpty() && !ok) { fill(); prompt_->setText(tr("Type a number.")); return; }
    if (c != cAngle) v = typedLength(v);
    if (c == cEpV || c == cLpV) v /= doc_.state().vScale();
    const auto cell = [&e](int k) -> std::optional<double>& { return k == cEpH ? e.epH : k == cEpV ? e.epV : k == cAngle ? e.angle : k == cLength ? e.length : k == cLpH ? e.lpH : e.lpV; };
    if (c < cEpH) return;
    cell(c) = ok ? std::optional(v) : std::nullopt;
    e.pick.reset();
    e.pickCentre.reset();
    auto& order = order_[static_cast<std::size_t>(r)];
    std::erase(order, c);
    if (ok) order.push_back(c);
    // More numbers than a feature needs would contradict each other: the oldest one goes.
    const bool arc = e.type == RowType::Cw || e.type == RowType::Ccw;
    if (e.type == RowType::Line || arc) {
        const bool started = r > 0 && rows_[static_cast<std::size_t>(r) - 1].epH && rows_[static_cast<std::size_t>(r) - 1].epV;
        const std::size_t most = r == 0 && !arc ? 3 : started ? (arc ? 3 : 2) : (arc ? 5 : 3);
        std::size_t used = 0;
        for (int k = cEpH; k < cCount; ++k) used += cell(k).has_value();
        // Of the numbers that were there, those that fit the new one stay: the other half of an end point, or the length with an angle.
        const bool end = c == cEpH || c == cEpV, place = c == cLpH || c == cLpV;
        const std::vector<int> spare = arc ? (place ? std::vector<int>{cEpH, cEpV, cAngle, cLpH, cLpV} : std::vector<int>{cLpH, cLpV, cAngle, cEpH, cEpV})
            : end ? std::vector<int>{cLength, cAngle, cLpH, cLpV, cEpH, cEpV}
            : place ? std::vector<int>{cLength, cEpH, cEpV, cAngle, cLpH, cLpV} : std::vector<int>{cEpH, cEpV, cLpH, cLpV, cAngle, cLength};
        for (const int k : spare) if (used > most && cell(k) && std::ranges::find(order, k) == order.end()) { cell(k).reset(); --used; }
        while (used > most && !order.empty()) { cell(order.front()).reset(); order.erase(order.begin()); --used; }
    }
    // A loaded line that follows starts somewhere else now. Its end point holds, so its angle and length are others.
    if (r + 1 < static_cast<int>(rows_.size())) {
        ExpertRow& n = rows_[static_cast<std::size_t>(r) + 1];
        const auto& typed_ = order_[static_cast<std::size_t>(r) + 1];
        if (n.type == RowType::Line && n.epH && n.epV && n.angle && n.length && std::ranges::find(typed_, int{cAngle}) == typed_.end() && std::ranges::find(typed_, int{cLength}) == typed_.end()) {
            n.angle.reset();
            n.length.reset();
            if (e.epH && e.epV) { const auto way = toExpert({{}, {{{{*e.epH, *e.epV}, {*n.epH, *n.epV}, {}, false}}}, false}); n.angle = way[1].angle; n.length = way[1].length; }
        }
    }
    fill();
    solve();
}
void ExpertPalette::addRow() {
    ExpertRow n;
    // The usual next line stands at a right angle to the last one.
    for (std::size_t i = rows_.size(); i-- > 0;) if (rows_[i].type == RowType::Line) { if (rows_[i].angle) n.angle = std::abs(std::remainder(*rows_[i].angle, 180.0)) < 1 ? 90 : 180; else if (rows_.size() == 1) n.angle = 90; break; }
    rows_.push_back(n);
    order_.emplace_back();
    fill();
    table_->setCurrentCell(static_cast<int>(rows_.size()) - 1, cLpH);
}
void ExpertPalette::solve() {
    const ExpertResult r = solveExpert(rows_);
    Sketch s;
    std::vector<Segment> lines = r.base;
    if (const auto ids = drawExpert(r, s); ids && !ids->empty()) lines = s.connected(ids->front()).profile();
    viewer_->setPreview(lines);
    filling_ = true;
    for (int i = 0; i < table_->rowCount(); ++i) {
        const auto st = r.status[static_cast<std::size_t>(i)];
        table_->item(i, cRef)->setBackground(st == RowStatus::Done ? QColor("#7fd49a") : st == RowStatus::Floating ? QColor("#9fd0f5") : QColor("#3c4650"));
        table_->item(i, cRef)->setForeground(st == RowStatus::Incomplete ? Qt::white : Qt::black);
    }
    filling_ = false;
    if (const int c = table_->currentRow(); c >= 0 && c < static_cast<int>(rows_.size())) prompt_->setText(coreText(r.prompt[static_cast<std::size_t>(c)]));
    if (r.askRow) emit choose(r.choices, static_cast<int>(*r.askRow), r.askCentre); else emit settled();
}
bool ExpertPalette::finish() {
    const ExpertResult r = solveExpert(rows_);
    if (r.base.empty()) { prompt_->setText(tr("There is no finished feature yet.")); return false; }
    // Nothing that is typed may get lost. The row that Enter added at the end does not count before something is typed in it.
    const auto untouched = [&](std::size_t k) { const ExpertRow& v = rows_[k]; return order_[k].empty() && !v.epH && !v.epV && !v.lpH && !v.lpV && !v.length; }; // an angle it can have from the start
    for (std::size_t k = 0; k < rows_.size(); ++k) {
        if (r.askRow != k && (r.status[k] == RowStatus::Done || (k > 0 && k + 1 == rows_.size() && untouched(k)))) continue;
        table_->setCurrentCell(static_cast<int>(k), cEpH);
        prompt_->setText(tr("Row %1 is not finished. Finish it or delete it first.").arg(k + 1));
        return false;
    }
    std::string error;
    State n = doc_.state();
    std::erase_if(loaded_, [&](int id) { return !n.sketch.find(id); });
    const bool changed = !loaded_.empty();
    const Element was = changed ? *n.sketch.find(loaded_.front()) : Element{};
    if (changed) n.sketch.erase(loaded_);
    Sketch& pen = n.pen();
    if (changed) { pen.depth = was.depth; pen.plane = was.plane; pen.group = was.group; } // it stays where it is, also when another one has become the current one
    if (const auto ids = drawExpert(r, pen); !ids) error = ids.error();
    else if (changed) for (const int id : *ids) { Element* e = n.sketch.find(id); e->air = air_; e->rapid = rapid_; }
    if (!error.empty()) { prompt_->setText(coreText(error)); return false; }
    rows_ = {ExpertRow{}};
    order_ = {{}};
    loaded_.clear();
    doc_.edit(tr("Geometry Expert"), [&](State& s) { s = std::move(n); });
    fill();
    solve();
    return true;
}
bool ExpertPalette::eventFilter(QObject* o, QEvent* e) {
    // A number typed in the table is not the key of a button in the geometry palette.
    if (o == table_ && e->type() == QEvent::ShortcutOverride) if (const auto* k = static_cast<QKeyEvent*>(e); !(k->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && !k->text().isEmpty() && k->text().at(0).isPrint()) { e->accept(); return true; }
    if (o == table_ && e->type() == QEvent::KeyPress) {
        const auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) { keyPressEvent(static_cast<QKeyEvent*>(e)); return true; }
    }
    return Palette::eventFilter(o, e);
}
void ExpertPalette::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        const int r = table_->currentRow();
        if ((e->modifiers() & Qt::ControlModifier) || (r >= 0 && rows_[static_cast<std::size_t>(r)].type == RowType::Close)) { finish(); return; }
        if (r + 1 < table_->rowCount()) table_->setCurrentCell(r + 1, table_->currentColumn()); else addRow();
        solve();
    } else if (e->key() == Qt::Key_Escape) close();
    else Palette::keyPressEvent(e);
}
