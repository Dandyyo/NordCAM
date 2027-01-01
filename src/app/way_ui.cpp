// The way of a turning tool to the cut and away from it, in the dialog of the process.
#include "way_ui.hpp"
#include "mill_form.hpp"
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Dialogs) };

// The points that are typed: X as a diameter, and Z. They are run from the top and down.
class PointRows : public QWidget {
public:
    PointRows(const QString& name, const std::vector<Point>& points, std::function<std::vector<Point>()> now) : now_(std::move(now)) {
        setObjectName(name);
        auto* all = new QVBoxLayout(this);
        all->setContentsMargins(0, 0, 0, 0);
        all->setSpacing(4);
        rows_ = new QVBoxLayout;
        rows_->setSpacing(4);
        all->addLayout(rows_);
        auto* buttons = new QHBoxLayout;
        all->addLayout(buttons);
        auto* more = new QToolButton;
        more->setText(Text::tr("Add a point"));
        more->setObjectName(name + "Add");
        auto* path = new QToolButton;
        path->setText(Text::tr("From the toolpath"));
        path->setObjectName(name + "Now");
        path->setToolTip(Text::tr("Takes the corners of the way in the toolpath as it is now. Choose Automatic and press Redo first to start from the automatic way."));
        buttons->addWidget(more);
        buttons->addWidget(path);
        buttons->addStretch(1);
        connect(more, &QToolButton::clicked, this, [this] { add(shown_.empty() ? Point{2, 50} : shown_.back().read()); });
        connect(path, &QToolButton::clicked, this, [this] { take(); });
        for (const Point p : points) add(p);
    }
    [[nodiscard]] bool empty() const { return shown_.empty(); }
    void take() {
        const auto points = now_ ? now_() : std::vector<Point>{};
        if (points.empty()) return;
        while (!shown_.empty()) remove(shown_.back().row);
        for (const Point p : points) add(p);
    }
    [[nodiscard]] std::vector<Point> read() const { std::vector<Point> out; for (const Row& r : shown_) out.push_back(r.read()); return out; }

private:
    struct Row { QWidget* row; QLabel* number; QDoubleSpinBox *x, *z; [[nodiscard]] Point read() const { return {z->value(), x->value() / 2}; } };
    void add(Point p) {
        auto* row = new QWidget;
        auto* l = new QHBoxLayout(row);
        l->setContentsMargins(0, 0, 0, 0);
        Row r{row, new QLabel, takes(millNumber(2 * p.x, -5000, 5000), Takes::Diameter), takes(millNumber(p.z, -10000, 10000), Takes::Z)};
        r.number->setMinimumWidth(14);
        auto* gone = new QToolButton;
        gone->setText(QStringLiteral("×"));
        gone->setToolTip(Text::tr("Take the point away"));
        l->addWidget(r.number);
        l->addWidget(new QLabel(QStringLiteral("X ⌀")));
        l->addWidget(r.x, 1);
        l->addWidget(new QLabel(QStringLiteral("Z")));
        l->addWidget(r.z, 1);
        l->addWidget(gone);
        connect(gone, &QToolButton::clicked, this, [this, row] { remove(row); });
        rows_->addWidget(row);
        shown_.push_back(r);
        name();
    }
    void remove(QWidget* row) {
        std::erase_if(shown_, [&](const Row& r) { return r.row == row; });
        rows_->removeWidget(row);
        row->hide();
        row->deleteLater();
        name();
    }
    void name() {
        for (std::size_t i = 0; i < shown_.size(); ++i) {
            const QString n = QString::number(i + 1);
            shown_[i].number->setText(n);
            shown_[i].x->setObjectName(objectName() + "X" + n);
            shown_[i].z->setObjectName(objectName() + "Z" + n);
        }
    }
    std::function<std::vector<Point>()> now_;
    QVBoxLayout* rows_;
    std::vector<Row> shown_;
};
} // namespace

WayBox wayBox(const Operation& op, const WaysNow& now) {
    auto* box = new QGroupBox(Text::tr("Way in and out"));
    auto* all = new QVBoxLayout(box);
    auto* grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    all->addLayout(grid);
    std::array<QComboBox*, 2> kinds{};
    std::array<PointRows*, 2> points{};
    for (const int i : {0, 1}) {
        const Way& way = i ? op.wayOut : op.wayIn;
        const QString name = i ? "wayOutPoint" : "wayInPoint";
        auto* kind = kinds[static_cast<std::size_t>(i)] = named(new QComboBox, i ? "wayOut" : "wayIn");
        kind->addItems({Text::tr("Automatic, clear of the work"), Text::tr("X first, then Z"), Text::tr("Z first, then X"), Text::tr("Straight, X and Z together"), Text::tr("Own points")});
        kind->setCurrentIndex(static_cast<int>(way.kind));
        kind->setToolTip(i ? Text::tr("How the tool goes from the cut to where it can go home. Automatic finds a way where neither the insert nor the holder meets the workpiece or the chuck. The others are run as they are chosen, and the process turns red when something is in the way.")
                           : Text::tr("How the tool goes from the tool change to the cut. Automatic finds a way where neither the insert nor the holder meets the workpiece or the chuck. The others are run as they are chosen, and the process turns red when something is in the way."));
        auto* rows = points[static_cast<std::size_t>(i)] = new PointRows(name, way.points, [now, i] { return now ? now()[static_cast<std::size_t>(i)] : std::vector<Point>{}; });
        rows->setToolTip(i ? Text::tr("The places the tip goes through, from the top and down. After the last one X goes home, and then Z. The points can also be dragged in the picture.")
                           : Text::tr("The places the tip goes through, from the top and down. Z is in place before X comes in to the first one, and after the last one it goes straight to the cut. The points can also be dragged in the picture."));
        grid->addWidget(new QLabel(i ? Text::tr("Way out") : Text::tr("Way in")), 2 * i, 0);
        grid->addWidget(kind, 2 * i, 1);
        grid->addWidget(rows, 2 * i + 1, 0, 1, 2);
        const auto show = [=] { rows->setVisible(kind->currentIndex() == static_cast<int>(WayKind::Points)); };
        QObject::connect(kind, &QComboBox::currentIndexChanged, box, show);
        QObject::connect(kind, &QComboBox::activated, box, [=](int k) { if (k == static_cast<int>(WayKind::Points) && rows->empty()) rows->take(); });
        show();
    }
    const bool contour = op.process == Process::Contour;
    const auto lead = leadRows(all, op, contour ? Text::tr("Own entry") : Text::tr("Own entry, finish cut"), contour ? Text::tr("Own exit") : Text::tr("Own exit, finish cut"), "entry", "exit");
    for (const LeadRow& r : lead) {
        r.on->setToolTip(Text::tr("The arc touches the shape and turns this angle away from it, and the line continues the arc. Radius 0 gives only a line at the angle. Unticked, the shortest free way is found."));
        r.radius->setToolTip(Text::tr("The radius of the arc between the line and the shape. 0 gives only the line."));
        r.angle->setToolTip(Text::tr("How far the arc turns away from the shape. With 90° the line stands straight out from it."));
        r.length->setToolTip(Text::tr("The length of the straight line at the other end of the arc."));
    }
    WayBox out;
    out.box = box;
    out.finishing = [lead](bool yes) { for (const LeadRow& r : lead) { r.on->setEnabled(yes); for (QWidget* b : {r.radius, r.angle, r.length}) b->setEnabled(yes && r.on->isChecked()); } };
    out.read = [=](Operation& n) {
        n.entry = lead[0].read();
        n.exit = lead[1].read();
        for (const int i : {0, 1}) {
            Way& way = i ? n.wayOut : n.wayIn;
            way.kind = static_cast<WayKind>(kinds[static_cast<std::size_t>(i)]->currentIndex());
            way.points = points[static_cast<std::size_t>(i)]->read();
        }
    };
    return out;
}
