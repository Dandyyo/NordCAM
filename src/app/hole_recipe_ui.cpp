#include "hole_recipe_ui.hpp"
#include "core/catalog.hpp"
#include "icons.hpp"
#include "mill_form.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QAbstractSpinBox>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QPushButton>
#include <QSettings>
#include <QSignalBlocker>
#include <algorithm>
#include <map>
#include <set>

using namespace nc;

namespace {
template <class W> W* explained(W* w, const char* id, const QString& name, const QString& text) {
    w->setObjectName(id);
    w->setToolTip(text);
    setBalloon(w, "<b>" + name + "</b><br>" + text);
    return w;
}
bool alike(const HoleGroup& a, const HoleGroup& b) { return a.plane == b.plane && a.holes == b.holes && a.diameter == b.diameter && a.top == b.top && a.depth == b.depth && a.tilt == b.tilt && a.through == b.through && a.rim == b.rim && a.rimDiameter == b.rimDiameter && a.rounded == b.rounded; }
bool alike(const FoundHoles& a, const FoundHoles& b) { return std::ranges::equal(a.holes, b.holes, [](const HoleGroup& x, const HoleGroup& y) { return alike(x, y); }) && std::ranges::equal(a.others, b.others, [](const HoleGroup& x, const HoleGroup& y) { return alike(x, y); }); }
} // namespace

HoleRecipeUi::HoleRecipeUi(QWidget* owner) : Palette(tr("Hole recipe"), owner, true) {
    place({330, 104});
    resize(680, 640);
    const QSettings kept;
    const HoleRules usual;
    const auto number = [&](const char* key, double v, double most, const QString& unit = QStringLiteral(" mm")) { return millNumber(kept.value(QStringLiteral("holeRecipe/") + key, v).toDouble(), 0, most, unit); };
    const auto tick = [&](const char* key, const QString& text, bool on) { auto* c = new QCheckBox(text); c->setChecked(kept.value(QStringLiteral("holeRecipe/") + key, on).toBool()); return c; };

    auto* pick = explained(new QPushButton(tr("From the selection")), "recipePick", tr("From the selection"), tr("Points and circles in the geometry, or holes, edges and points on a model. With a whole model selected all its holes are found."));
    connect(pick, &QPushButton::clicked, this, &HoleRecipeUi::fetch);
    body()->addWidget(pick);

    form_ = new QFormLayout;
    side_ = explained(new QComboBox, "recipeSide", tr("Spindle"), tr("The spindle that holds the part while the holes are made."));
    side_->addItems({tr("Main spindle"), tr("Second spindle")});
    centre_ = explained(tick("centre", tr("Centre drill first"), usual.centre), "recipeCentre", tr("Centre drill first"), tr("The widest centre drill that leaves no mark around the hole."));
    chamfer_ = explained(tick("chamfer", tr("Chamfer the mouth, wider by"), usual.chamfer), "recipeChamfer", tr("Chamfer the mouth"), tr("With a chamfer mill that goes straight down. It is left out under a wider hole."));
    wider_ = explained(number("wider", usual.wider, 50), "recipeWider", tr("Chamfer"), tr("How much wider the chamfer is than the hole or the thread, in diameter. 0.5 is a chamfer of 0.25."));
    past_ = explained(number("past", usual.past, 100), "recipePast", tr("Past a hole that goes through"), tr("How far the full diameter of the drill goes past the other side."));
    under_ = explained(number("under", usual.under, 100), "recipeUnder", tr("Room under a tap or a reamer"), tr("From the tip of the tap to the full diameter at the bottom of the hole. In a hole that goes through, the drill goes further instead."));
    peck_ = explained(number("peck", usual.peck, 100, QStringLiteral(" × ⌀")), "recipePeck", tr("Pecks when deeper than"), tr("Deeper holes are drilled in pecks, with the drill all the way out each time. 0 = never. Your own start values for holes come first."));
    form_->addRow(tr("Spindle"), side_);
    form_->addRow(centre_);
    form_->addRow(chamfer_, wider_);
    chamfer_->setMinimumHeight(wider_->sizeHint().height());
    form_->addRow(tr("Past a hole that goes through"), past_);
    form_->addRow(tr("Room under a tap or a reamer"), under_);
    form_->addRow(tr("Pecks when deeper than"), peck_);
    body()->addLayout(form_);

    hint_ = new QLabel;
    hint_->setObjectName("recipeHint");
    hint_->setWordWrap(true);
    setLook(hint_, "note");
    body()->addWidget(hint_);
    list_ = new QScrollArea;
    list_->setObjectName("recipeList");
    list_->setWidgetResizable(true);
    list_->setMinimumSize(560, 300);
    setBalloon(list_, tr("<b>Holes</b><br>Holes with the same diameter and depth are together. Under them is what is going to be made, in that order."));
    body()->addWidget(list_, 1);
    sum_ = new QLabel;
    sum_->setObjectName("recipeSum");
    sum_->setWordWrap(true);
    body()->addWidget(sum_);
    put_ = explained(new QPushButton(tr("Put in the process list")), "recipePut", tr("Put in the process list"), tr("The processes can be changed there before Do It. What is in the list now is replaced."));
    body()->addWidget(put_);
    run_ = explained(new QPushButton(tr("Do It")), "recipeDoIt", tr("Do It"), tr("Puts the processes in the process list, and makes the operations. What is in the list now is replaced."));
    setLook(run_, "go");
    run_->setFocusPolicy(Qt::NoFocus);
    addHeader(run_);

    connect(put_, &QPushButton::clicked, this, [this] { make(false); });
    connect(run_, &QPushButton::clicked, this, [this] { make(true); });
    for (QCheckBox* c : {centre_, chamfer_}) connect(c, &QCheckBox::toggled, this, &HoleRecipeUi::work);
    for (QDoubleSpinBox* b : {wider_, past_, under_, peck_}) connect(b, &QDoubleSpinBox::valueChanged, this, &HoleRecipeUi::work);
    connect(side_, &QComboBox::activated, this, [this] { // the same holes, seen from the other one
        if (found_.holes.empty()) return;
        const auto all = find(spindle(), true);
        if (!all) { side_->setCurrentIndex(1 - side_->currentIndex()); emit problem(all.error()); return; }
        take(spindle(), *all);
    });
}

HoleRules HoleRecipeUi::rules() const { return {centre_->isChecked(), chamfer_->isChecked(), wider_->value(), under_->value(), past_->value(), peck_->value()}; }
Side HoleRecipeUi::spindle() const { return choice() && side_->currentIndex() == 1 ? Side::Sub : Side::Main; }
Side HoleRecipeUi::selected() const { return choice() && side() == Side::Sub ? Side::Sub : Side::Main; }

void HoleRecipeUi::showEvent(QShowEvent* e) {
    Palette::showEvent(e);
    if (e->spontaneous()) return;
    // What is selected now comes first. The same holes, or those of the last time when nothing is, are as they were left.
    if (const auto now = find(selected(), false); now && !alike(*now, found_)) take(selected(), *now); else work();
}
void HoleRecipeUi::fetch() {
    const auto all = find(selected(), false);
    if (!all) { emit problem(all.error()); return; }
    take(selected(), *all);
}
void HoleRecipeUi::take(Side side, const FoundHoles& now) {
    side_->setCurrentIndex(side == Side::Sub ? 1 : 0);
    found_ = now;
    build();
}
void HoleRecipeUi::refresh() { if (isVisible()) work(); }
void HoleRecipeUi::forget() {
    close();
    found_ = {};
    build();
}

void HoleRecipeUi::build() {
    wishes_ = wishesFor(found_, tools(), turns());
    rows_.clear();
    auto* w = new QWidget;
    auto* all = new QVBoxLayout(w);
    all->setContentsMargins(8, 8, 8, 8);
    all->setSpacing(10);
    all->setSizeConstraint(QLayout::SetMinimumSize); // what is under each of them changes, and nothing is to be squeezed
    for (std::size_t i = 0; i < wishes_.size(); ++i) {
        HoleWish& wish = wishes_[i];
        const auto id = [&](const char* what) { return (what + std::to_string(i)); };
        const QString name = holeGroupName(wish.holes);
        Row r;
        r.was = wish;
        r.title = new QLabel(name);
        setLook(r.title, "heading");
        all->addWidget(r.title);
        r.kind = explained(new QComboBox, id("recipeKind").c_str(), name, tr("What is made of these holes."));
        for (int k = 0; k < kHoleKinds; ++k) r.kind->addItem(holeKindName(static_cast<HoleKind>(k)));
        r.kind->setCurrentIndex(static_cast<int>(wish.kind));
        r.thread = explained(new QComboBox, id("recipeThread").c_str(), tr("Thread"), tr("The threads that a hole with this diameter can be for. The most likely one is at the top."));
        r.threads = threadsFor(wish.holes);
        for (const int t : r.threads) r.thread->addItem(QString::fromStdString(threadSizes()[static_cast<std::size_t>(t)].name));
        const auto at = std::ranges::find(r.threads, wish.thread);
        r.thread->setCurrentIndex(at == r.threads.end() ? -1 : static_cast<int>(at - r.threads.begin()));
        r.wide = explained(takes(millNumber(0, 0, 1000), Takes::Diameter), id("recipeWide").c_str(), tr("Diameter"), tr("The diameter of the finished hole. A point has none."));
        r.depth = explained(millNumber(wish.depth, 0, 5000), id("recipeDepth").c_str(), tr("Depth"), tr("The depth with the full diameter. The drawing does not have it."));
        r.wide->setPrefix(QStringLiteral("⌀"));
        for (QDoubleSpinBox* b : {r.wide, r.depth}) b->setKeyboardTracking(true); // what they come to is seen at once, also in the button
        auto* line = new QHBoxLayout;
        line->addWidget(r.kind, 2);
        line->addWidget(r.thread, 1);
        line->addWidget(r.wide, 1);
        line->addWidget(r.depth, 1);
        all->addLayout(line);
        r.steps = new QWidget;
        r.steps->setObjectName(QString::fromStdString(id("recipeSteps")));
        all->addWidget(r.steps);
        connect(r.kind, &QComboBox::currentIndexChanged, this, [this, i](int k) { wishes_[i].kind = static_cast<HoleKind>(k); work(); });
        connect(r.thread, &QComboBox::currentIndexChanged, this, [this, i](int k) { wishes_[i].thread = k < 0 ? -1 : rows_[i].threads[static_cast<std::size_t>(k)]; work(); });
        connect(r.wide, &QDoubleSpinBox::valueChanged, this, [this, i](double v) { wishes_[i].holes.diameter = v; work(); });
        connect(r.depth, &QDoubleSpinBox::valueChanged, this, [this, i](double v) { wishes_[i].depth = v; work(); });
        rows_.push_back(r);
    }
    all->addStretch();
    list_->setWidget(w);
    work();
}
void HoleRecipeUi::work() {
    QSettings keep;
    const HoleRules how = rules();
    for (const auto& [key, v] : std::initializer_list<std::pair<const char*, QVariant>>{{"centre", how.centre}, {"chamfer", how.chamfer}, {"wider", how.wider}, {"under", how.under}, {"past", how.past}, {"peck", how.peck}}) keep.setValue(QStringLiteral("holeRecipe/") + key, v);
    wider_->setEnabled(how.chamfer);
    form_->setRowVisible(side_, choice());
    hint_->setVisible(wishes_.empty());
    hint_->setText(tr("Select a model, some of its holes, or circles and points in the geometry, and press the button above. Each hole then gets all its tools at once, and you see what is going to be made before it is."));
    list_->setVisible(!wishes_.empty());
    const std::vector<Tool> have = tools();
    std::map<std::pair<Process, int>, Operation> started; // the same tool comes back for other holes
    const auto steps = holeSteps(wishes_, how, have, [&](Process p, int tool) { const auto [i, other] = started.try_emplace({p, tool}); if (other) i->second = fresh(p, tool, spindle()); return i->second; });
    int lacking = 0;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const Row& r = rows_[i];
        const HoleKind k = wishes_[i].kind;
        const HoleWish& was = r.was;
        r.title->setText(holeGroupName(was.holes) + (was.middle ? ", " + tr("in the middle") : was.under > 0 ? ", " + tr("under ⌀%1").arg(len(was.under)) : QString()));
        const bool threaded = k == HoleKind::Tap || k == HoleKind::MillThread;
        r.thread->setVisible(threaded);
        r.wide->setVisible(was.holes.diameter <= 0 && !threaded && k != HoleKind::Skip);
        r.depth->setVisible(wishes_[i].holes.depth <= 0 && k != HoleKind::Skip);
        delete r.steps->layout();
        for (QWidget* old : r.steps->findChildren<QWidget*>(Qt::FindDirectChildrenOnly)) { old->hide(); old->deleteLater(); }
        auto* g = new QGridLayout(r.steps);
        g->setContentsMargins(14, 0, 0, 0);
        g->setVerticalSpacing(2);
        g->setColumnStretch(1, 1);
        int row = 0;
        for (const HoleStep& s : steps[i]) {
            auto *picture = new QLabel, *text = new QLabel(s.text);
            picture->setPixmap((s.tool >= 0 ? toolIcon(have[static_cast<std::size_t>(s.tool)]) : uiIcon("alert")).pixmap(18, 18));
            if (s.tool < 0) setLook(text, s.needed ? "problem" : "dim");
            g->addWidget(picture, row, 0);
            g->addWidget(text, row++, 1);
        }
        r.steps->setVisible(row > 0);
        lacking += std::ranges::any_of(steps[i], [](const HoleStep& s) { return s.needed && s.tool < 0; });
    }
    made_ = holeWork(steps);
    std::set<int> used;
    for (const Operation& o : made_) used.insert(o.toolId);
    QStringList told;
    if (!made_.empty()) told << tr("%1 operations with %2 tools.").arg(made_.size()).arg(used.size());
    if (lacking) told << tr("%n line(s) above are left out, because something is missing.", nullptr, lacking);
    sum_->setText(told.join(' '));
    sum_->setVisible(!told.isEmpty());
    setLook(sum_, lacking ? "warning" : "");
    run_->setEnabled(!made_.empty());
    put_->setEnabled(!made_.empty());
}
void HoleRecipeUi::make(bool run) {
    if (auto* b = qobject_cast<QAbstractSpinBox*>(focusWidget())) b->interpretText(); // a number that is being typed
    // What was fetched can have been changed or deleted since.
    const auto now = find(spindle(), true);
    if (!now || !alike(*now, found_)) {
        found_ = now.value_or(FoundHoles{});
        build();
        emit problem(tr("The holes are not as they were when they were fetched. Look at the list once more."));
        return;
    }
    work();
    if (made_.size() > 99) { emit problem(tr("There is only room for 99 processes in the list. Select fewer holes.")); return; }
    if (!made_.empty() && use(std::vector<Operation>(made_), run)) close();
}
