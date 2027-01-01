// The window where the user draws a jaw: the measures, a table of the steps, and the jaw from the side and from the front.
#include "dialogs.hpp"
#include "editor.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QTableWidget>
#include <algorithm>
#include <cmath>

using namespace nc;

namespace {
struct Text { Q_DECLARE_TR_FUNCTIONS(Jaws) };

// The jaw from the side above, and the whole set as the tool sees it below, on the same scale.
class JawPicture : public QWidget {
public:
    std::function<const JawShape&()> value;
    std::function<int()> chosen;
    int count{3};
    JawPicture() { setMinimumSize(330, 430); }
    void paintEvent(QPaintEvent*) override {
        const JawShape& j = value();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        if (!j.problem().empty()) { p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap, Text::tr("The jaw is drawn when the measures are right.")); return; }
        const QColor metal("#d9a441"), edge("#33424f"), work("#8fb4d6");
        const double outer = j.inner / 2 + j.length, top = 250.0 * height() / 430.0;
        const auto slices = j.slices();
        const auto held = static_cast<std::size_t>(std::clamp(chosen(), 0, static_cast<int>(j.steps.size()) - 1));
        // From the side: the front to the right, the centre line below.
        const double k = std::min((width() - 130.0) / j.height, (top - 40) / outer), left = (width() - 60 - j.height * k) / 2, axis = top - 14;
        const auto at = [&](double depth, double r) { return QPointF(left + (j.height - depth) * k, axis - r * k); };
        double before = 0;
        for (std::size_t i = 0; i < held; ++i) before = j.steps[i].depth;
        p.setPen(Qt::NoPen);
        p.setBrush(work);
        const JawStep& step = j.steps[held];
        p.drawRect(QRectF(at(step.depth, step.diameter / 2), QPointF(at(before, 0).x() + 26, axis)));
        QPolygonF side;
        side << at(slices.front().from, outer - slices.front().offFrom);
        for (const auto& s : slices) side << at(s.to, outer - s.offTo);
        for (auto s = slices.rbegin(); s != slices.rend(); ++s) side << at(s->to, s->wallTo) << at(s->from, s->wallFrom);
        p.setPen(QPen(edge, 1));
        p.setBrush(metal);
        p.drawPolygon(side);
        p.setPen(QPen(theme().error, 1.2, Qt::DashDotLine));
        p.drawLine(QPointF(8, axis), QPointF(width() - 8, axis));
        // The step that holds the work is in the accent colour, with its measures.
        QPolygonF holds;
        for (const auto& s : slices) if (s.to > before + 1e-6 && s.from < step.depth - 1e-6) holds << at(s.from, s.wallFrom) << at(s.to, s.wallTo);
        holds << at(step.depth, held + 1 < j.steps.size() ? j.steps[held + 1].diameter / 2 : j.inner / 2);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(theme().accent, 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(holds);
        const QColor quiet = palette().color(QPalette::WindowText);
        const QFontMetricsF font(p.font());
        std::vector<double> taken; // how far to the left each line of depths is written
        double front = 0;
        for (std::size_t i = 0; i < j.steps.size(); ++i) {
            const JawStep& s = j.steps[i];
            const QPen thin(i == held ? theme().accent : theme().dim, 1, Qt::DotLine);
            const double y = at(0, s.diameter / 2).y();
            p.setPen(thin);
            p.drawLine(QPointF(at((front + s.depth) / 2, 0).x(), y), QPointF(width() - 62, y));
            p.setPen(i == held ? theme().accent : quiet);
            p.drawText(QRectF(width() - 60, y - 9, 58, 18), Qt::AlignVCenter | Qt::AlignLeft, "⌀" + len(s.diameter));
            // The depth from the front stands below the centre line, on a line of its own when it would touch the one before.
            const QString deep = len(s.depth);
            const double x = at(s.depth, 0).x(), wide = font.horizontalAdvance(deep) / 2;
            std::size_t line = 0;
            while (line < taken.size() && x + wide + 6 > taken[line]) ++line;
            if (line == taken.size()) taken.push_back(0);
            taken[line] = x - wide;
            p.setPen(thin);
            p.drawLine(QPointF(x, at(0, i + 1 < j.steps.size() ? j.steps[i + 1].diameter / 2 : j.inner / 2).y()), QPointF(x, axis + 3 + static_cast<double>(line) * font.height()));
            p.setPen(i == held ? theme().accent : quiet);
            p.drawText(QRectF(x - 40, axis + 3 + static_cast<double>(line) * font.height(), 80, font.height()), Qt::AlignCenter, deep);
            front = s.depth;
        }
        const double below = axis + 6 + static_cast<double>(taken.size()) * font.height(); // where the picture from the front begins
        // From the front.
        Held h;
        h.drawn = j;
        h.jawWidth = j.width;
        const double inner = j.inner / 2;
        for (int i = 0; i < count; ++i) h.jaws.push_back({.angle = 360.0 * i / count, .grip = step.diameter / 2, .inner = inner, .outer = outer, .end = j.endRadius});
        const double room = height() - below, m = std::min(room / 2 - 6, width() / 2.0 - 6) / std::hypot(outer, j.width / 2);
        p.translate(width() / 2.0, below + room / 2);
        for (const HeldJaw& one : h.jaws) {
            p.save();
            p.rotate(-one.angle);
            drawJawEnd(p, h, one, m, metal);
            p.restore();
        }
        p.setPen(QPen(edge, 1));
        p.setBrush(work);
        p.drawEllipse(QPointF(0, 0), step.diameter / 2 * m, step.diameter / 2 * m);
    }
};

class JawDialog : public QDialog {
public:
    JawDialog(QWidget* parent, const JawShape& start, int step, int count) : QDialog(parent), shape_(start), saved_(start), step_(step) {
        setObjectName("jawDialog");
        setWindowTitle(Text::tr("Draw jaws"));
        auto* all = new QVBoxLayout(this);
        auto* row = new QHBoxLayout;
        all->addLayout(row, 1);

        auto* files = new QVBoxLayout;
        row->addLayout(files);
        files->addWidget(new QLabel(Text::tr("Jaws in the folder")));
        list_ = new QListWidget;
        list_->setObjectName("jawFiles");
        list_->setWhatsThis(Text::tr("<b>Jaws in the folder</b><br>One file for each jaw, in the folder «jaws» beside the program. Copy a file to the same folder on another computer to use it there."));
        list_->setMinimumWidth(230);
        list_->setWordWrap(true);
        files->addWidget(list_, 1);
        const auto button = [&](const char* id, const QString& text, const QString& tip, auto f) {
            auto* b = new QPushButton(text);
            b->setObjectName(id);
            b->setToolTip(tip);
            b->setAutoDefault(false);
            connect(b, &QPushButton::clicked, this, f);
            return b;
        };
        files->addWidget(rowWidget({button("jawSave", Text::tr("Save"), Text::tr("Saves the jaw in the folder under the name it has."), [this] { save(QString::fromStdString(shape_.name)); }),
                                    button("jawSaveAs", Text::tr("Save as…"), Text::tr("Saves the jaw as a new file with another name."), [this] {
                                        bool ok = false;
                                        const QString n = QInputDialog::getText(this, Text::tr("Save the jaw"), Text::tr("Name"), QLineEdit::Normal, QString::fromStdString(shape_.name), &ok);
                                        if (ok) save(n);
                                    })}));
        files->addWidget(button("jawFolder", Text::tr("Show the folder"), Text::tr("Opens the folder with the files, so that they can be copied to another computer."), [] { QDir().mkpath(jawDir()); openOutside(jawDir()); }));
        connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* i) { open(i->text()); });

        auto* middle = new QVBoxLayout;
        row->addLayout(middle);
        auto* form = new QFormLayout;
        middle->addLayout(form);
        name_ = new QLabel;
        name_->setObjectName("jawName");
        name_->setTextFormat(Qt::PlainText);
        form->addRow(Text::tr("Name"), name_);
        comment_ = new QLineEdit;
        comment_->setObjectName("jawComment");
        form->addRow(Text::tr("Comment"), comment_);
        connect(comment_, &QLineEdit::textEdited, this, [this](const QString& t) { shape_.comment = t.toStdString(); });
        const auto field = [&](const char* id, const QString& label, double JawShape::* f, double lo, double hi, const QString& tip, const QString& unit = QStringLiteral(" mm")) {
            auto* b = unitBox(unit, 2);
            b->setObjectName(id);
            b->setRange(lo, hi);
            b->setButtonSymbols(QAbstractSpinBox::NoButtons);
            b->setToolTip(tip);
            form->addRow(label, b);
            fields_.emplace_back(b, f);
            connect(b, &QDoubleSpinBox::valueChanged, this, [this, f](double v) { if (busy_) return; shape_.*f = v; look(); });
            return b;
        };
        field("shapeLength", Text::tr("Length, along the radius"), &JawShape::length, 1, 1000, Text::tr("From the inner end to the outer end."));
        field("shapeWidth", Text::tr("Width"), &JawShape::width, 1, 1000, Text::tr("Across the jaw, seen from the front."));
        field("shapeHeight", Text::tr("Height, from the chuck"), &JawShape::height, 1, 1000, Text::tr("From the chuck to the front of the jaw."));
        field("shapeInner", Text::tr("Diameter of the inner end"), &JawShape::inner, 0, 2000, Text::tr("Where the jaw ends towards the centre, behind the steps, when it stands as it was bored."));
        auto* end = field("shapeEnd", Text::tr("Radius of the outer end"), &JawShape::endRadius, 0, 1000, Text::tr("The end that is farthest from the work, seen from the front."));
        end->setSpecialValueText(Text::tr("Flat"));
        field("shapeChamfer", Text::tr("Chamfer outside at the front"), &JawShape::chamfer, 0, 200, Text::tr("45 degrees, on the outer edge at the front."));
        auto* nose = field("shapeNose", Text::tr("Width of the inner end"), &JawShape::noseWidth, 0, 1000, Text::tr("Narrower than the jaw gives a pointed jaw, with more room for the tool."));
        nose->setSpecialValueText(Text::tr("As wide as the jaw"));
        angle_ = field("shapeNoseAngle", Text::tr("Angle of the pointed sides"), &JawShape::noseAngle, 1, 90, Text::tr("Between the side and the middle of the jaw, on each side. It counts only when the inner end is narrower than the jaw."), QStringLiteral("°"));

        middle->addWidget(new QLabel(Text::tr("Steps, from the front and in")));
        table_ = new QTableWidget(0, 4);
        table_->setObjectName("jawSteps");
        table_->setHorizontalHeaderLabels({Text::tr("Depth"), Text::tr("Diameter"), Text::tr("Angle"), Text::tr("Corner radius")});
        for (const auto& [c, text] : {std::pair{0, Text::tr("From the front of the jaw to the bottom of the step.")}, {1, Text::tr("At the bottom of the step.")}, {2, Text::tr("Of the wall. Positive when it is wider at the front.")}, {3, Text::tr("In the corner at the bottom of the step.")}}) table_->horizontalHeaderItem(c)->setToolTip(text);
        table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table_->setSelectionBehavior(QAbstractItemView::SelectRows);
        table_->setSelectionMode(QAbstractItemView::SingleSelection);
        table_->setMinimumSize(440, 150);
        table_->setWhatsThis(Text::tr("<b>Steps</b><br>Depth: from the front of the jaw to the bottom of the step. Diameter: at the bottom of the step. Angle: of the wall, positive when it is wider at the front. Corner radius: in the corner at the bottom. The step that is selected holds the work."));
        middle->addWidget(table_, 1);
        connect(table_, &QTableWidget::cellChanged, this, [this](int r, int c) {
            if (busy_) return;
            const auto typed = sumOf(table_->item(r, c)->text());
            const double v = typed.value_or(0);
            if (typed && std::abs(v) <= 5000) { JawStep& s = shape_.steps[static_cast<std::size_t>(r)]; (c == 0 ? s.depth : c == 1 ? s.diameter : c == 2 ? s.angle : s.radius) = c == 2 ? v : typedLength(v); }
            QMetaObject::invokeMethod(this, [this] { fill(); }, Qt::QueuedConnection);
        });
        connect(table_, &QTableWidget::itemSelectionChanged, this, [this] { if (busy_ || table_->currentRow() < 0) return; step_ = table_->currentRow(); look(); });
        more_ = button("jawMore", Text::tr("Add a step"), Text::tr("Puts a new step behind the last one."), [this] {
            const JawStep s = shape_.steps.empty() ? JawStep{} : shape_.steps.back();
            const double deep = shape_.steps.empty() ? 0 : s.depth;
            shape_.steps.push_back({std::min(shape_.height, deep + std::max(1.0, std::min(10.0, (shape_.height - deep) / 2))), std::max(shape_.inner, s.diameter - std::min(20.0, (s.diameter - shape_.inner) / 2)), 0, 0});
            step_ = static_cast<int>(shape_.steps.size()) - 1;
            fill();
        });
        less_ = button("jawLess", Text::tr("Take the step away"), Text::tr("Takes away the step that is selected in the table."), [this] {
            if (shape_.steps.size() < 2) return;
            shape_.steps.erase(shape_.steps.begin() + step_);
            fill();
        });
        middle->addWidget(rowWidget({more_, less_}));

        picture_ = new JawPicture;
        picture_->value = [this]() -> const JawShape& { return shape_; };
        picture_->chosen = [this] { return step_; };
        picture_->count = std::clamp(count, 1, kMaxJaws);
        row->addWidget(picture_, 1);
        problem_ = new QLabel;
        problem_->setObjectName("jawProblem");
        problem_->setWordWrap(true);
        problem_->setMinimumHeight(34);
        all->addWidget(problem_);
        auto* b = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        use_ = b->button(QDialogButtonBox::Ok);
        use_->setText(Text::tr("Use in the chuck"));
        connect(b, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(b, &QDialogButtonBox::rejected, this, &QDialog::reject);
        all->addWidget(b);
        fill();
        refreshFiles();
    }
    [[nodiscard]] const JawShape& shape() const { return shape_; }
    [[nodiscard]] int step() const { return step_; }

private:
    void fill() {
        busy_ = true;
        name_->setText(QString::fromStdString(shape_.name));
        comment_->setText(QString::fromStdString(shape_.comment));
        comment_->setCursorPosition(0);
        for (const auto& [b, f] : fields_) b->setValue(shape_.*f);
        step_ = std::clamp(step_, 0, std::max(0, static_cast<int>(shape_.steps.size()) - 1));
        table_->setRowCount(static_cast<int>(shape_.steps.size()));
        for (int r = 0; r < table_->rowCount(); ++r) {
            const JawStep& s = shape_.steps[static_cast<std::size_t>(r)];
            const std::array<QString, 4> t{len(s.depth), len(s.diameter), num(s.angle), len(s.radius)};
            for (int c = 0; c < 4; ++c) { if (!table_->item(r, c)) table_->setItem(r, c, new QTableWidgetItem); table_->item(r, c)->setText(t[static_cast<std::size_t>(c)]); }
        }
        if (!table_->selectionModel()->isRowSelected(step_)) table_->selectRow(step_);
        busy_ = false;
        look();
    }
    void look() {
        const QString p = coreText(shape_.problem());
        problem_->setText(p.isEmpty() ? Text::tr("The step that is selected in the table holds the work.") : "<span style='color:" + theme().error.name() + "'>" + p + "</span>");
        use_->setEnabled(p.isEmpty());
        more_->setEnabled(shape_.steps.size() < kMaxJawSteps);
        less_->setEnabled(shape_.steps.size() > 1);
        angle_->setEnabled(shape_.noseWidth > 0 && shape_.noseWidth < shape_.width - 1e-9);
        picture_->update();
    }
    void refreshFiles() {
        list_->clear();
        for (const QString& f : jawFiles()) list_->addItem(QFileInfo(f).completeBaseName());
        for (int i = 0; i < list_->count(); ++i) if (list_->item(i)->text() == QString::fromStdString(shape_.name)) list_->setCurrentRow(i);
    }
    void open(const QString& name) {
        if (shape_ != saved_ && QMessageBox::question(this, Text::tr("Draw jaws"), Text::tr("The jaw has changes that are not saved. Open the other one anyway?")) != QMessageBox::Yes) return refreshFiles();
        const auto j = loadJaw(name + ".ncamjaw");
        if (!j) { QMessageBox::warning(this, Text::tr("Draw jaws"), Text::tr("The file could not be read as a jaw: %1").arg(name)); return refreshFiles(); }
        shape_ = saved_ = *j;
        step_ = 0;
        fill();
    }
    void save(const QString& typed) {
        QString name = typed.trimmed();
        if (name.endsWith(".ncamjaw", Qt::CaseInsensitive)) name.chop(8);
        name = name.trimmed();
        while (name.endsWith('.')) name.chop(1); // Windows drops it
        for (const QChar c : name) if (QStringLiteral("\\/:*?\"<>|").contains(c) || c.unicode() < 32) name.clear();
        if (name.isEmpty()) { QMessageBox::warning(this, Text::tr("Save the jaw"), Text::tr("Give the jaw a name without any of these characters: \\ / : * ? \" < > |")); return; }
        const QString file = name + ".ncamjaw";
        // Only the file that this jaw was read from, as it was then, is written over without asking. The copy in the part can be older than the file.
        const auto there = loadJaw(file);
        if (!(there && name.toStdString() == saved_.name && *there == saved_) && jawFiles().contains(file, Qt::CaseInsensitive) && QMessageBox::question(this, Text::tr("Save the jaw"), Text::tr("There is a jaw called %1 already. Replace it?").arg(name)) != QMessageBox::Yes) return;
        if (const QString e = saveJaw(file, shape_); !e.isEmpty()) { QMessageBox::warning(this, Text::tr("Save the jaw"), e); return; }
        shape_.name = name.toStdString();
        saved_ = shape_;
        fill();
        refreshFiles();
    }
    JawShape shape_, saved_;
    int step_{0};
    bool busy_{false};
    std::vector<std::pair<QDoubleSpinBox*, double JawShape::*>> fields_;
    QListWidget* list_;
    QLabel *name_, *problem_;
    QLineEdit* comment_;
    QTableWidget* table_;
    QPushButton *more_, *less_, *use_;
    QDoubleSpinBox* angle_{nullptr};
    JawPicture* picture_;
};
} // namespace

void drawJawEnd(QPainter& p, const Held& h, const HeldJaw& j, double k, const QColor& colour) {
    // What is behind a step is seen under the step, so the inner part is drawn first.
    std::vector<double> walls{j.inner, j.grip};
    if (h.drawn) {
        walls = {j.inner};
        for (auto s = h.drawn->steps.rbegin(); s != h.drawn->steps.rend(); ++s) walls.push_back(s->diameter / 2 + j.shift);
    }
    for (std::size_t i = 0; i < walls.size(); ++i) {
        QPolygonF q;
        for (const Point c : h.across(j, walls[i])) q << QPointF(c.z * k, -c.x * k);
        p.setPen(QPen(QColor("#33424f"), 1));
        p.setBrush(colour.darker(100 + static_cast<int>(18 * (walls.size() - 1 - i))));
        p.drawPolygon(q);
    }
}

std::optional<std::pair<JawShape, int>> editJaw(QWidget* parent, const JawShape& start, int step, int count) {
    JawDialog d(parent, start, step, count);
    if (d.exec() != QDialog::Accepted) return {};
    return std::pair{d.shape(), d.step()};
}
