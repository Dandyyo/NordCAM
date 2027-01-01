// The window where all the tools for holes are chosen at once.
#pragma once
#include "hole_recipe.hpp"
#include "palette.hpp"
#include <expected>

class HoleRecipeUi : public Palette {
    Q_OBJECT
public:
    explicit HoleRecipeUi(QWidget* owner);
    // The holes that are selected now, or those of the last time once more, as they are now.
    std::function<std::expected<FoundHoles, QString>(nc::Side side, bool again)> find;
    std::function<nc::Side()> side;                 // the spindle that what is selected belongs to
    std::function<bool()> choice;                   // there are two spindles to choose between
    std::function<bool()> turns;                    // the spindle can drill in the middle
    std::function<std::vector<nc::Tool>()> tools;
    std::function<nc::Operation(nc::Process, int tool, nc::Side side)> fresh;
    std::function<bool(const std::vector<nc::Operation>&, bool run)> use; // to the process list, and then to operations
    void fetch();                                   // from the selection
    void refresh();                                 // the tools, the units and the machine can be others now
    void forget();                                  // another part was opened
    [[nodiscard]] const std::vector<HoleWish>& wishes() const { return wishes_; }
signals:
    void problem(const QString& text);
protected:
    void showEvent(QShowEvent* e) override;
private:
    struct Row { HoleWish was; QLabel* title; class QComboBox *kind, *thread; class QDoubleSpinBox *wide, *depth; QWidget* steps; std::vector<int> threads; };
    void take(nc::Side side, const FoundHoles& now);
    void build();                                   // the list, after other holes were fetched
    void work();                                    // what the rules and the choices come to
    void make(bool run);
    [[nodiscard]] HoleRules rules() const;
    [[nodiscard]] nc::Side spindle() const;
    [[nodiscard]] nc::Side selected() const;        // the spindle for what is selected
    FoundHoles found_;
    std::vector<HoleWish> wishes_;
    std::vector<Row> rows_;
    std::vector<nc::Operation> made_;
    class QComboBox* side_;
    class QFormLayout* form_;
    class QCheckBox *centre_, *chamfer_;
    class QDoubleSpinBox *wider_, *under_, *past_, *peck_;
    QScrollArea* list_;
    QLabel *hint_, *sum_;
    class QPushButton *run_, *put_;
};
