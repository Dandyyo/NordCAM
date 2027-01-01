// Floating palettes, tile lists and the trashcan: the pieces the interface is made of.
#pragma once
#include <QApplication>
#include <QIcon>
#include <QLabel>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>
#include <set>
#include <vector>

// The hourglass, for as long as it lives.
struct Wait {
    Wait() { QApplication::setOverrideCursor(Qt::WaitCursor); }
    ~Wait() { QApplication::restoreOverrideCursor(); }
    Wait(const Wait&) = delete;
    Wait& operator=(const Wait&) = delete;
};

// A small window that stays above the main window and never blocks it.
class Palette : public QWidget {
    Q_OBJECT
public:
    Palette(const QString& title, QWidget* owner, bool resizable = false);
    void setTitle(const QString& t) { title_->setText(t); setWindowTitle(t); }
    [[nodiscard]] QVBoxLayout* body() const { return body_; }
    void addHeader(QWidget* w);                 // extra buttons in the title bar
    void place(QPoint offset);                  // where it opens, from the top left of the main window
    void under(Palette* p);                     // stays below that one until the user has dragged it somewhere else
    void putBack();                             // to its first place and size
    void keep();                                // remembers the size that the user gave it
    void open();
    void grow();                                // what is in it has become higher
    void follow();                              // the main window has moved, and the palette goes with it
    void toTop();                               // another form in it starts at the top
    std::function<bool()> onClose;              // false keeps it open
signals:
    void closed();
    void escaped();
    void visibilityChanged(bool on);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void closeEvent(QCloseEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void moveEvent(QMoveEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    void fold();
    [[nodiscard]] QRect room() const;           // the part of the screen it can use
    void fit();
    void stay();                                // inside the screen, as close as it can to where the user has it
    bool clear();                               // from under the palette it belongs below; true when it got another place
    QWidget *header_, *content_, *owner_, *tall_{nullptr}; // `tall`: what scrolls it on a low screen
    QHBoxLayout* top_;
    QLabel* title_;
    QVBoxLayout* body_;
    QPoint grab_, offset_{40, 120}, first_{40, 120};
    QPoint wanted_;      // where the user has it; it stands higher while it would go below the screen
    const Palette* above_{nullptr};
    QPoint put_;         // where it was moved to so that it stays inside the screen
    QSize unfolded_;
    bool moving_{false}, placed_{false}, rounded_{false}, sized_{false};
    const bool resizable_;
    QString key_, sizeKey_; // where its place and its size are kept in the settings
};

// The mouse wheel over a field in a form with a bar scrolls the form, and does not change the number. In the field that is
// being used it does, but not when that field comes under the mouse while the form is scrolled.
[[nodiscard]] bool scrollsInstead(QObject* under, QEvent* wheel);

// A button with a picture; the text becomes the tooltip and the balloon.
QToolButton* iconButton(const QIcon& icon, const QString& name, const QString& balloon, int size = 28);
void setBalloon(QWidget* w, const QString& text);
void withKey(QWidget* w, const QString& key); // after the name in the balloon and the tooltip
// The names under the pictures, in every palette at once. Off, they come when the mouse is there.
[[nodiscard]] bool namesShown();
void showNames(bool on);
// Buttons that belong together, under a small heading.
struct Section { QString heading; std::vector<QWidget*> buttons; };
QLayout* sections(const std::vector<Section>& all, int columns, int sectionsInARow);
// What is written when the mouse stays on a widget. With `full` it is the balloon, which every control has.
QString helpFor(QWidget* w, QPoint at, bool full);

struct Tile {
    int number{1};
    QIcon icon;
    QString title, detail, tip;
    bool error{false}, locked{false}, markers{false}, extra{false}, off{false};
    bool note{false}; // something to look at, but not wrong
    QString mark{};   // stands first in the line below the title, in the accent colour
};

// A column of numbered places; some may be empty.
class TileList : public QScrollArea {
    Q_OBJECT
public:
    TileList(const QString& kind, int limit, QWidget* parent = nullptr);
    void setTiles(std::vector<Tile> tiles);
    [[nodiscard]] const std::set<int>& selection() const { return selected_; } // tile numbers
    void select(const std::set<int>& tiles);
    void setLarge(bool on);
    [[nodiscard]] bool large() const { return large_; }
    void setHint(const QString& text) { hint_ = text; } // shown while the list is empty
    void reveal(int number);
    [[nodiscard]] bool droppedBetween() const { return between_; } // the last drop was on the line above the tile
    // Where new tiles go: before this tile, or 0 for last. With a hint, a click on the line between two tiles sets it.
    void setInsertHint(const QString& text) { insertHint_ = text; }
    // The empty place that was clicked last, or 0. It is coloured, and "+" uses it.
    [[nodiscard]] int emptyPlace() const { return empty_; }
    void setInsertAt(int number);
    [[nodiscard]] int insertAt() const { return insertAt_; }
    [[nodiscard]] QPoint centre(int number) const; // in canvas coordinates, for tests
    [[nodiscard]] const Tile* tile(int number) const { return find(number); }
    [[nodiscard]] QWidget* canvas() const { return widget(); }
signals:
    void opened(int number, Qt::KeyboardModifiers m);        // double click, also on an empty place
    void clicked(int number, Qt::KeyboardModifiers m);
    void dropped(const QString& kind, const QList<int>& what, int at, Qt::KeyboardModifiers m);
    void menuRequested(int number, QPoint global);
    void selectionChanged();
private:
    friend class TileCanvas;
    void layoutTiles();
    [[nodiscard]] const Tile* find(int number) const;
    QString kind_, hint_, insertHint_;
    int limit_, insertAt_{0}, empty_{0};
    bool large_{true};
    std::vector<Tile> tiles_;
    std::set<int> selected_;
    int anchor_{0};
    bool between_{false};
};

// Text that can be long: as high as it has to be, until it gets a bar to scroll with.
class ScrolledText : public QScrollArea {
    Q_OBJECT
public:
    explicit ScrolledText(int most, QWidget* parent = nullptr);
    void setText(const QString& html);
    [[nodiscard]] QString text() const { return label_->text(); }
protected:
    void resizeEvent(QResizeEvent*) override;
private:
    void fit();
    QLabel* label_;
    int most_;
};

class Trash : public QLabel {
    Q_OBJECT
public:
    explicit Trash(QWidget* parent = nullptr);
signals:
    void dropped(const QString& kind, const QList<int>& what);
protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
};

// Machining functions can be dragged onto the process list.
class DragButton : public QToolButton {
    Q_OBJECT
public:
    DragButton(QString kind, int value) : kind_(std::move(kind)), value_(value) {}
signals:
    void doubleClicked(Qt::KeyboardModifiers m);
protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
private:
    QString kind_;
    int value_;
    QPoint from_;
};

// New place for every tile when `moved` is dropped at `to`: tiles in the way are pushed down.
std::vector<std::pair<int, int>> rearrange(std::vector<int> tiles, std::vector<int> moved, int to);
