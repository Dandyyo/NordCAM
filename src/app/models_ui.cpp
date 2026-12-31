// The body bag, the pictures of the models, and their properties.
#include "dialogs.hpp"
#include "panels.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <BRepMesh_IncrementalMesh.hxx>
#include <BRep_Tool.hxx>
#include <Poly_Triangulation.hxx>
#include <QColorDialog>
#include <QComboBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <TopExp_Explorer.hxx>
#include <TopoDS.hxx>
#include <gp_Quaternion.hxx>
#include <algorithm>
#include <deque>
#include <limits>

using namespace nc;

namespace {
// The triangles of a model in the workspace; it is given some when it has never been shown.
template <class F> void triangles(const TopoDS_Shape& s, F&& each) {
    bool all = true;
    for (TopExp_Explorer x(s, TopAbs_FACE); x.More(); x.Next()) { TopLoc_Location l; all = all && !BRep_Tool::Triangulation(TopoDS::Face(x.Current()), l).IsNull(); }
    if (!all) {
        const cad::Extents e = cad::extents(s);
        BRepMesh_IncrementalMesh(s, std::max(0.01, (e.hi - e.lo).Modulus() * 0.002), false, 0.35, true);
    }
    for (TopExp_Explorer x(s, TopAbs_FACE); x.More(); x.Next()) {
        TopLoc_Location l;
        const Handle(Poly_Triangulation) t = BRep_Tool::Triangulation(TopoDS::Face(x.Current()), l);
        if (t.IsNull()) continue;
        for (int i = 1; i <= t->NbTriangles(); ++i) {
            int a = 0, b = 0, c = 0;
            t->Triangle(i).Get(a, b, c);
            each(t->Node(a).Transformed(l).XYZ(), t->Node(b).Transformed(l).XYZ(), t->Node(c).Transformed(l).XYZ());
        }
    }
}
QImage render(const TopoDS_Shape& s, const QColor& colour, QSize size) {
    // Seen from the same corner as "Isometric": X up, and Z to the right.
    const gp_XYZ eye = gp_XYZ(0.45, 1, 0.55).Normalized(), right = gp_XYZ(1, 0, 0).Crossed(eye).Normalized(), up = eye.Crossed(right);
    struct Corner { double x, y, z; };
    std::vector<std::array<Corner, 3>> all;
    std::vector<double> light;
    double lo[2]{1e300, 1e300}, hi[2]{-1e300, -1e300};
    const gp_XYZ lamp = (eye + up * 0.55 - right * 0.35).Normalized();
    triangles(s, [&](const gp_XYZ& a, const gp_XYZ& b, const gp_XYZ& c) {
        gp_XYZ n = (b - a).Crossed(c - a);
        if (n.Modulus() < 1e-12) return;
        n.Normalize();
        std::array<Corner, 3> t{};
        std::size_t i = 0;
        for (const gp_XYZ* p : {&a, &b, &c}) {
            t[i] = {p->Dot(right), -p->Dot(up), p->Dot(eye)};
            lo[0] = std::min(lo[0], t[i].x); hi[0] = std::max(hi[0], t[i].x);
            lo[1] = std::min(lo[1], t[i].y); hi[1] = std::max(hi[1], t[i].y);
            ++i;
        }
        all.push_back(t);
        light.push_back(std::abs(n.Dot(lamp)));
    });
    QImage out(size, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    if (all.empty()) return out;
    const int w = size.width(), h = size.height();
    const double edge = 0.06 * std::min(w, h), wide = std::max(1e-6, hi[0] - lo[0]), high = std::max(1e-6, hi[1] - lo[1]), k = std::min((w - 2 * edge) / wide, (h - 2 * edge) / high);
    const double dx = w / 2.0 - (lo[0] + hi[0]) / 2 * k, dy = h / 2.0 - (lo[1] + hi[1]) / 2 * k;
    const auto count = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<double> depth(count, -std::numeric_limits<double>::max());
    std::vector<float> shade(count, -1);
    for (std::size_t n = 0; n < all.size(); ++n) {
        auto t = all[n];
        for (Corner& c : t) { c.x = c.x * k + dx; c.y = c.y * k + dy; }
        const double area = (t[1].x - t[0].x) * (t[2].y - t[0].y) - (t[2].x - t[0].x) * (t[1].y - t[0].y);
        if (std::abs(area) < 1e-12) continue;
        const int x0 = std::max(0, static_cast<int>(std::floor(std::min({t[0].x, t[1].x, t[2].x})))), x1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({t[0].x, t[1].x, t[2].x}))));
        const int y0 = std::max(0, static_cast<int>(std::floor(std::min({t[0].y, t[1].y, t[2].y})))), y1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({t[0].y, t[1].y, t[2].y}))));
        for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
            const double px = x + 0.5, py = y + 0.5;
            const double a = ((t[1].x - px) * (t[2].y - py) - (t[2].x - px) * (t[1].y - py)) / area, b = ((t[2].x - px) * (t[0].y - py) - (t[0].x - px) * (t[2].y - py)) / area, c = 1 - a - b;
            if (a < -1e-9 || b < -1e-9 || c < -1e-9) continue;
            const double z = a * t[0].z + b * t[1].z + c * t[2].z;
            const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
            if (z > depth[i]) { depth[i] = z; shade[i] = static_cast<float>(light[n]); }
        }
    }
    const double step = 0.03 * std::max(wide, high); // a jump in depth like this is an edge
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        const auto i = static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x);
        if (shade[i] < 0) continue;
        bool line = x == 0 || y == 0 || x == w - 1 || y == h - 1;
        if (!line) for (const std::size_t j : {i - 1, i + 1, i - static_cast<std::size_t>(w), i + static_cast<std::size_t>(w)}) line = line || shade[j] < 0 || depth[i] - depth[j] > step || std::abs(shade[i] - shade[j]) > 0.16f;
        const double f = line ? 0.28 : 0.42 + 0.72 * static_cast<double>(shade[i]);
        out.setPixelColor(x, y, QColor(std::min(255, static_cast<int>(colour.red() * f)), std::min(255, static_cast<int>(colour.green() * f)), std::min(255, static_cast<int>(colour.blue() * f))));
    }
    return out;
}
} // namespace

QColor modelColour(const Body& b) {
    static const std::array usual{QColor(150, 165, 180), QColor(190, 160, 120), QColor(130, 170, 140), QColor(165, 145, 180)};
    const QColor own(b.colour);
    return !b.colour.isEmpty() && own.isValid() ? own : usual[static_cast<std::size_t>(std::max(0, b.uid)) % usual.size()];
}
QPixmap modelPicture(const TopoDS_Shape& s, const QColor& colour, QSize size, double ratio) {
    struct Known { TopoDS_Shape shape; QColor colour; QSize size; double ratio; QPixmap picture; };
    static std::deque<Known> known; // newest first
    for (const Known& k : known) if (k.shape.IsPartner(s) && k.shape.Location().Transformation().GetRotation().IsEqual(s.Location().Transformation().GetRotation()) && k.colour == colour && k.size == size && k.ratio == ratio) return k.picture;
    const QSize big = size * ratio * 2; // half the size again, for smooth edges
    QPixmap p = QPixmap::fromImage(render(s, colour, big).scaled(size * ratio, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    p.setDevicePixelRatio(ratio);
    known.push_front({s, colour, size, ratio, p});
    if (known.size() > 60) known.pop_back();
    return p;
}

// ---- Body bag ---------------------------------------------------------------------
BodyBag::BodyBag(Document& doc, QWidget* owner) : Palette(tr("Body bag"), owner, true), doc_(doc) {
    place({330, 560});
    list_ = new QListWidget;
    list_->setViewMode(QListView::IconMode);
    list_->setIconSize({120, 84});
    list_->setGridSize({140, 122});
    list_->setResizeMode(QListView::Adjust);
    list_->setMovement(QListView::Static);
    list_->setWordWrap(true);
    list_->setTextElideMode(Qt::ElideMiddle);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setEditTriggers(QAbstractItemView::EditKeyPressed);
    list_->setContextMenuPolicy(Qt::CustomContextMenu);
    list_->setMinimumSize(300, 140);
    setBalloon(list_, tr("<b>Body bag</b><br>Models that are put away from the workspace. Double-click to take one out again. With Models chosen over the workspace, a double-click on a model puts it here. F2 gives it another name, and a right-click has the rest."));
    empty_ = new QLabel(tr("The bag is empty. Choose Models over the workspace, and double-click a model to put it here."));
    empty_->setWordWrap(true);
    setLook(empty_, "dim");
    body()->addWidget(empty_);
    body()->addWidget(list_);
    const auto takeOut = [this](const std::vector<int>& ids) { doc_.edit(tr("Take out of the bag"), [&](State& s) { for (Body& b : s.bodies) if (std::ranges::find(ids, b.uid) != ids.end()) b.visible = true; }); };
    connect(list_, &QListWidget::itemDoubleClicked, this, [this, takeOut](QListWidgetItem* i) { QMetaObject::invokeMethod(this, [takeOut, uid = i->data(Qt::UserRole).toInt()] { takeOut({uid}); }, Qt::QueuedConnection); });
    connect(list_, &QListWidget::itemChanged, this, [this](QListWidgetItem* i) { if (!filling_) QMetaObject::invokeMethod(this, [this, uid = i->data(Qt::UserRole).toInt(), t = i->text().trimmed()] { rename(uid, t); }, Qt::QueuedConnection); });
    connect(list_, &QListWidget::customContextMenuRequested, this, [this, takeOut](QPoint p) {
        QListWidgetItem* i = list_->itemAt(p);
        if (!i) return;
        if (!i->isSelected()) list_->setCurrentItem(i);
        std::vector<int> ids;
        for (const auto* k : list_->selectedItems()) ids.push_back(k->data(Qt::UserRole).toInt());
        QMenu m;
        m.addAction(tr("Take out of the bag"), this, [=] { takeOut(ids); });
        m.addAction(tr("Rename…"), this, [this, i] { list_->editItem(i); });
        m.addAction(tr("Properties…"), this, [this, uid = i->data(Qt::UserRole).toInt()] { emit propertiesWanted(uid); });
        m.addSeparator();
        m.addAction(tr("Delete"), this, [this, ids] { doc_.edit(tr("Delete"), [&](State& s) { for (const int u : ids) s.removeBody(u); }); });
        m.exec(list_->viewport()->mapToGlobal(p));
    });
}
void BodyBag::rename(int uid, const QString& name) {
    const Body* b = doc_.state().body(uid);
    if (!b || b->name == name) return;
    if (name.isEmpty()) return refresh();
    doc_.edit(tr("Rename"), [&](State& s) { for (Body& o : s.bodies) if (o.uid == uid) o.name = name; });
}
void BodyBag::refresh() {
    filling_ = true;
    std::set<int> keep;
    for (const auto* i : list_->selectedItems()) keep.insert(i->data(Qt::UserRole).toInt());
    list_->clear();
    for (const Body& b : doc_.state().bodies) {
        if (b.visible) continue;
        auto* i = new QListWidgetItem(QIcon(modelPicture(b.shape, modelColour(b), list_->iconSize(), devicePixelRatioF())), b.name, list_);
        i->setData(Qt::UserRole, b.uid);
        i->setFlags(i->flags() | Qt::ItemIsEditable);
        const cad::Extents e = cad::extents(b.shape);
        i->setToolTip(QStringLiteral("<b>%1</b><br>Z %2 × X %3 × Y %4 %5").arg(b.name.toHtmlEscaped(), len(e.hi.Z() - e.lo.Z()), len(e.hi.X() - e.lo.X()), len(e.hi.Y() - e.lo.Y()), lengthUnit())
            + (b.comment.isEmpty() ? QString() : "<br>" + b.comment.toHtmlEscaped()));
        i->setSelected(keep.contains(b.uid));
    }
    empty_->setVisible(list_->count() == 0);
    list_->setVisible(list_->count() > 0);
    filling_ = false;
}

// ---- Properties -------------------------------------------------------------------
ModelProperties::ModelProperties(Document& doc, QWidget* owner) : Palette(tr("Model"), owner), doc_(doc) {
    place({700, 130});
    connect(this, &Palette::escaped, this, &QWidget::close);
    auto* all = new QHBoxLayout;
    body()->addLayout(all);
    picture_ = new QLabel;
    picture_->setFixedSize(230, 170);
    auto* left = new QVBoxLayout;
    left->addWidget(picture_);
    left->addStretch(1);
    all->addLayout(left);
    auto* right = new QVBoxLayout;
    all->addLayout(right);
    auto* form = new QFormLayout;
    right->addLayout(form);
    name_ = new QLineEdit;
    name_->setObjectName("modelName");
    comment_ = new QLineEdit;
    comment_->setObjectName("modelComment");
    material_ = new QComboBox;
    material_->setObjectName("modelMaterial");
    colour_ = new QPushButton;
    colour_->setObjectName("modelColour");
    auto* usual = new QPushButton(tr("Usual colour"));
    form->addRow(tr("Name"), name_);
    form->addRow(tr("Material"), material_);
    form->addRow(tr("Colour"), rowWidget({colour_, usual}));
    form->addRow(tr("Comment"), comment_);
    facts_ = new QLabel;
    facts_->setObjectName("modelFacts");
    facts_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    facts_->setMinimumWidth(320);
    right->addWidget(facts_);
    connect(name_, &QLineEdit::editingFinished, this, [this] { if (const QString t = name_->text().trimmed(); !t.isEmpty()) change([t](Body& b) { b.name = t; }); else refresh(); });
    connect(comment_, &QLineEdit::editingFinished, this, [this] { change([t = comment_->text()](Body& b) { b.comment = t; }); });
    connect(material_, &QComboBox::activated, this, [this](int i) { change([i](Body& b) { b.material = i - 1; }); });
    connect(colour_, &QPushButton::clicked, this, [this] {
        const Body* b = doc_.state().body(uid_);
        if (!b) return;
        if (const QColor c = QColorDialog::getColor(modelColour(*b), this, tr("Colour")); c.isValid()) change([c](Body& o) { o.colour = c.name(); });
    });
    connect(usual, &QPushButton::clicked, this, [this] { change([](Body& b) { b.colour.clear(); }); });
}
void ModelProperties::change(const std::function<void(Body&)>& f) {
    const Body* b = doc_.state().body(uid_);
    if (!b) return;
    Body n = *b;
    f(n);
    if (n.name == b->name && n.comment == b->comment && n.material == b->material && n.colour == b->colour) return;
    doc_.edit(tr("Properties"), [&](State& s) { for (Body& o : s.bodies) if (o.uid == uid_) { o.name = n.name; o.comment = n.comment; o.material = n.material; o.colour = n.colour; } });
}
void ModelProperties::show(int uid) { uid_ = uid; refresh(); open(); activateWindow(); }
void ModelProperties::refresh() {
    const State& s = doc_.state();
    const Body* b = s.body(uid_);
    if (!b) { uid_ = 0; if (isVisible()) close(); return; }
    setTitle(tr("Model: %1").arg(b->name));
    if (!name_->hasFocus()) name_->setText(b->name);
    if (!comment_->hasFocus()) comment_->setText(b->comment);
    const auto& list = materials();
    const auto usual = static_cast<std::size_t>(std::clamp(s.setup.material, 0, static_cast<int>(list.size()) - 1));
    { const QSignalBlocker quiet(material_); material_->clear(); material_->addItem(tr("As the document (%1)").arg(list[usual].name)); for (const Material& m : list) material_->addItem(m.name); material_->setCurrentIndex(std::clamp(b->material, -1, static_cast<int>(list.size()) - 1) + 1); }
    QPixmap dot(28, 16);
    dot.fill(modelColour(*b));
    colour_->setIcon(QIcon(dot));
    colour_->setIconSize(dot.size());
    colour_->setText(tr("Choose…"));
    picture_->setPixmap(modelPicture(b->shape, modelColour(*b), picture_->size(), devicePixelRatioF()));
    if (!measured_.IsEqual(b->shape)) {
        measured_ = b->shape;
        physical_ = cad::physical(b->shape);
        box_ = cad::extents(b->shape);
        turned_ = 0;
        triangles(b->shape, [this](const gp_XYZ& p, const gp_XYZ& q, const gp_XYZ& r) { for (const auto* k : {&p, &q, &r}) turned_ = std::max(turned_, 2 * std::hypot(k->X(), k->Y())); });
    }
    const Material& m = list[b->material >= 0 && b->material < static_cast<int>(list.size()) ? static_cast<std::size_t>(b->material) : usual];
    const gp_Trsf seen = s.spindleFrame(b->second).Inverted();
    gp_XYZ centre = physical_.centre;
    seen.Transforms(centre);
    double z0 = b->second ? s.secondZ - box_.lo.Z() : box_.lo.Z(), z1 = b->second ? s.secondZ - box_.hi.Z() : box_.hi.Z();
    if (z0 > z1) std::swap(z0, z1);
    QStringList use;
    for (const bool k : {false, true}) {
        if (s.work(k).partFrom == Source::Model && s.work(k).partId == uid_) use << tr("finished part");
        if (s.work(k).stockFrom == Source::Model && s.work(k).stockId == uid_) use << tr("stock");
    }
    if (const auto n = std::ranges::count(s.operations, uid_, &Operation::model)) use << tr("%1 operations").arg(n);
    const bool in = inches();
    const auto grams = physical_.volume / 1000 * m.density;
    QStringList rows;
    const auto row = [&rows](const QString& name, const QString& value) { rows << "<tr><td style='padding-right:14px'>" + name + "</td><td><b>" + value + "</b></td></tr>"; };
    row(tr("Length in Z"), lenUnit(box_.hi.Z() - box_.lo.Z()));
    row(tr("Size in X and Y"), QStringLiteral("%1 × %2").arg(len(box_.hi.X() - box_.lo.X()), lenUnit(box_.hi.Y() - box_.lo.Y())));
    row(tr("Largest turned diameter"), "⌀" + lenUnit(turned_));
    row(tr("From Z to Z"), QStringLiteral("%1 … %2").arg(len(z0), lenUnit(z1)));
    if (physical_.solid) {
        row(tr("Volume"), in ? num(physical_.volume / 16387.064) + " in³" : num(physical_.volume / 1000) + " cm³");
        row(tr("Weight"), (in ? num(grams / 453.59237) + " lb" : grams >= 1000 ? num(grams / 1000) + " kg" : num(grams, 1) + " g") + QStringLiteral(" (%1 g/cm³)").arg(num(m.density)));
    }
    row(tr("Surface"), in ? num(physical_.area / 645.16, 2) + " in²" : num(physical_.area / 100, 1) + " cm²");
    row(tr("Centre of gravity"), QStringLiteral("Z %1  X %2  Y %3").arg(len(centre.Z()), len(centre.X()), len(centre.Y())));
    row(tr("Built of"), (physical_.solid ? tr("Solid, %1 faces, %2 edges") : tr("Sheet, %1 faces, %2 edges")).arg(physical_.faces).arg(physical_.edges));
    row(tr("Spindle"), b->second ? tr("Second") : tr("Main"));
    row(tr("Used as"), use.isEmpty() ? tr("nothing yet") : use.join(", "));
    facts_->setText("<table>" + rows.join(QString()) + "</table>");
}
