// The geometry palette: sub-palettes, dialogs, drawing with the mouse,
// connecting, dimensions, and Geometry Expert.
#pragma once
#include "core/expert.hpp"
#include "document.hpp"
#include "palette.hpp"
#include "viewer.hpp"
#include <map>

class QTableWidget;

struct Field {
    enum Type { Number, Check, Choice, Text } type{Number};
    QString key, label;
    double value{0};
    QStringList choices{};
    QString text{};
};
struct Input {
    std::map<QString, double> values;
    std::map<QString, QString> texts;
    std::vector<nc::Point> points;
    bool typed{false};          // the points were typed instead of selected
    bool last{false};           // the form closes after this
    double operator[](const char* key) const { const auto i = values.find(key); return i == values.end() ? 0 : i->second; }
    [[nodiscard]] QString text(const char* key) const { const auto i = texts.find(key); return i == texts.end() ? QString() : i->second; }
};
struct Form {
    QString title;
    QStringList points{};       // descriptor points; each is selected in the workspace or typed
    bool anyNumber{false};      // one or more selected points
    std::vector<Field> fields{};
    std::function<QString(const Input&)> make; // empty when it worked, otherwise what is wrong
    QString note{};
    bool stays{true};           // has the button that keeps the dialog open
};
// A dialog with fields and two buttons: create and close (Enter), create and stay (Shift+Enter).
// A form that does not stay has one button instead: OK.
class FormPalette : public Palette {
    Q_OBJECT
public:
    explicit FormPalette(QWidget* owner);
    void show(const Form& f, const QString& h, const QString& v, double vScale);
    void offerPoints(const std::vector<nc::Point>& selected); // from the workspace
    void set(const QString& key, double value);
    void setText(const QString& key, const QString& text);
    void setPoint(int index, nc::Point p);
    [[nodiscard]] nc::Point point(int index) const; // what stands in the fields
    void setTyped(bool on);
    bool apply(bool stay);
    [[nodiscard]] Input values() const; // of the fields, without the points
    [[nodiscard]] QString problem() const { return problem_->text(); }
signals:
    void applied();             // made with Enter, just before the dialog closes
    void finished();            // done with the dialog, back to the main palette
    void changed();             // a number, a tick or a choice
protected:
    void keyPressEvent(QKeyEvent*) override;
private:
    struct Row { QToolButton* typed; class QDoubleSpinBox *h, *v; };
    Form form_;
    QWidget* content_{};
    std::vector<Row> rows_;
    std::map<QString, QWidget*> edits_;
    std::vector<nc::Point> selected_;
    double scale_{1};
    QLabel* problem_{};
};

class ExpertPalette : public Palette {
    Q_OBJECT
public:
    ExpertPalette(Document& doc, Viewer* viewer, QWidget* owner);
    void begin();
    void load(int feature);     // an existing shape
    void setRow(int row, const nc::ExpertRow& r); // for tests and loading
    bool finish();
    [[nodiscard]] const std::vector<nc::ExpertRow>& rows() const { return rows_; }
signals:
    void choose(const std::vector<nc::Point>& answers, int row, bool centre);
    void settled();             // no question is open any more
public slots:
    void pick(int row, int answer);
protected:
    void keyPressEvent(QKeyEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void solve();
    void headings();
    void headAngle();
    void fill();
    void addRow();
    void edited(int row, int column);
    void setType(int row, nc::RowType t);
    Document& doc_;
    Viewer* viewer_;
    QTableWidget* table_{};
    QLabel* prompt_{};
    std::vector<QToolButton*> types_;
    std::vector<nc::ExpertRow> rows_;
    std::vector<std::vector<int>> order_; // columns of each row, oldest entry first
    std::vector<int> loaded_;             // the features that the rows replace, and what they were
    bool air_{false}, rapid_{false};
    bool filling_{false};
};

enum class Take { Section, Spun, Outline, Picked, Holes };

class GeometryUi : public QObject {
    Q_OBJECT
public:
    GeometryUi(Document& doc, Viewer* viewer, QWidget* owner);
    [[nodiscard]] Palette* palette() const { return main_; }
    [[nodiscard]] Palette* dimensions() const { return dims_; }
    [[nodiscard]] FormPalette* form() const { return form_; }
    [[nodiscard]] ExpertPalette* expert() const { return expert_; }
    void press(const QString& tool);     // any button of any geometry palette, by its picture name
    void back();                         // the Return button
    void closeAll();                     // another part is opened
    void openForm(const Form& f);
    bool take(Take how);
    bool connectSelected();
    void reverseArcs();
    void change(const QString& what, const std::function<void(nc::Element&)>& f); // selected elements
    void selectShape(int feature);
    [[nodiscard]] int pending() const { return static_cast<int>(answers_.size()); }
    void answer(const std::vector<int>& picked); // the open question about several solutions
    // One undo step; `f` returns what is wrong, and then nothing is changed.
    QString edit(const QString& what, const std::function<QString(State&)>& f);
signals:
    void problem(const QString& text);
    void hint(const QString& text);

private:
    struct Tool { QString name, label, balloon; std::function<void()> run; };
    struct Picked { std::vector<nc::Element> points, lines, circles, curves, features; };
    enum class Draw { None, Point, Line, Circle, Shape };
    void build();
    void sub(const QString& name, const QString& title, const std::vector<Tool>& tools);
    void smart(int button);
    [[nodiscard]] Picked picked() const;
    [[nodiscard]] std::vector<nc::OrderedShape> shapes() const;
    void show(const QString& tool, Form f);
    void report(const QString& error) { if (!error.isEmpty()) emit problem(error); }
    void choose(const QString& title, const std::vector<nc::Element>& answers, bool several, std::function<void(std::vector<int>)> done);
    void showAnswers();
    void startDraw(Draw d);
    void click(nc::Point p);
    void finishDraw();
    [[nodiscard]] std::vector<nc::Segment> drawn(std::optional<nc::Point> cursor) const;
    void addDimension(DimKind k);
    [[nodiscard]] std::vector<Dimension> dimensionsFor(DimKind k) const;
    void storeDimensions(std::vector<Dimension> made);
    void askForMeasure();
    void measureSelection();
    void placeDimension(nc::Point p);
    void stopMeasuring();
    void fromSolids();
    [[nodiscard]] QString h() const;
    [[nodiscard]] QString v() const;
    Document& doc_;
    Viewer* viewer_;
    QWidget* owner_;
    Palette *main_, *dims_, *ask_;
    std::map<QString, Palette*> subs_;
    std::map<QString, std::function<void()>> tools_;
    FormPalette* form_;
    std::optional<DimKind> measure_;    // the function that is on
    std::vector<Dimension> placing_;    // follows the mouse until it is placed
    std::map<DimKind, QToolButton*> dimButtons_;
    QLabel* dimHint_{nullptr};
    ExpertPalette* expert_;
    std::vector<nc::Element> answers_;
    std::vector<bool> chosen_;
    bool several_{false};
    std::function<void(std::vector<int>)> done_;
    Draw draw_{Draw::None};
    std::vector<nc::Point> clicked_;
    nc::Point typedLast_;       // what the form had for the line that is drawn: only another point is a new one
    Input drawInput_;
    bool manyDims_{false};
    bool expertAsks_{false};            // the question that is open is from the Geometry Expert
};
