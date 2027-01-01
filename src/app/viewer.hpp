// 3D workspace on top of the Open CASCADE viewer.
#pragma once
#include "document.hpp"
#include "cad/pick.hpp"
#include "core/milling.hpp"
#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <AIS_Triangulation.hxx>
#include <Graphic3d_ArrayOfTriangles.hxx>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>
#include <AIS_RubberBand.hxx>
#include <Graphic3d_ClipPlane.hxx>
#include <SelectMgr_EntityOwner.hxx>
#include <TopTools_DataMapOfShapeInteger.hxx>
#include <V3d_View.hxx>
#include <map>
#include <set>

// What a click on a model takes. Auto takes faces, whole holes and edges, and follows the process that waits.
enum class PickMode { Auto, Faces, Holes, Outlines, Edges, Points, Bodies };
enum class PickFor { Anything, Holes, Outlines, Faces }; // what that process can use
// Something under the mouse: a model, some pieces of one, or one element of the geometry.
struct Target {
    Uid body{0};
    nc::cad::Pieces shapes{};           // nothing here is the whole model
    int geometry{0};
    bool elsewhere{false};              // the geometry is in a workgroup that is only shown
    gp_Pnt at{};
    friend bool operator==(const Target& a, const Target& b);
};
Q_DECLARE_METATYPE(Target)
enum class Choose { Replace, Toggle, Add, Remove };

// The circles beside the marked shape: where the tool runs, and what can be chosen with a click.
enum class Offset { Outer, On, Inner };
// And the way of the cut, which some processes can turn. A line to turn runs in the direction the tool goes.
struct OffsetChoice { std::vector<Offset> can{}; Offset now{Offset::Outer}; bool turns{false}, reverse{false}; std::optional<nc::Approach> turning{}; };

// The colours of the comparison with the finished part: what is left, up to a distance.
struct LeftBand { double upTo; QColor colour; };
const std::vector<LeftBand>& leftBands();

// The surface of a solid in blocks, ready for the graphics card.
struct SolidBlocks {
    struct Block { std::size_t number; std::uint64_t stamp; Handle(Graphic3d_ArrayOfTriangles) triangles; }; // no triangles: nothing is there
    nc::Solid::Open open{nc::Solid::Open::No};
    std::vector<Block> blocks;
};

class Viewer : public QWidget {
    Q_OBJECT
public:
    explicit Viewer(QWidget* parent = nullptr);
    ~Viewer() override;
    QPaintEngine* paintEngine() const override { return nullptr; }

    void show(const State& s);
    [[nodiscard]] std::size_t shownPaths() const { return paths_.size(); }
    void showPaths(const std::vector<nc::OperationResult>& results, const State& s, const std::set<int>& operations); // empty = all
    // Stocks and chucks are each seen from their own spindle. `length` tells where the second one is: a point there is at Z = -(z + length).
    void showStock(const std::array<nc::Region, 2>& stocks, const std::array<std::vector<nc::ThreadCut>, 2>& threads, double length, bool section, bool translucent,
                   const std::array<std::shared_ptr<const nc::Solid>, 2>& solids = {}, // a stock that is not round any more is shown from its solid
                   const std::array<SolidBlocks, 2>& made = {});                       // what is made of its surface already
    // The surface of a solid, beside the window. `drawn` is what the window has of it, and only the rest is made.
    [[nodiscard]] SolidBlocks drawnBlocks(std::size_t spindle, bool section) const;
    [[nodiscard]] static SolidBlocks newBlocks(const nc::Solid& solid, const SolidBlocks& drawn);
    void hideStock();
    void setFinished(const std::array<nc::Region, 2>& parts); // what the stock is coloured against; empty = not at all
    [[nodiscard]] const nc::Comparison& comparison(std::size_t spindle) const { return compared_[spindle]; }
    void showLeft(std::size_t spindle, nc::Point p, const QString& text); // a place on the edge of the stock, as that spindle sees it
    // The active chuck turns red when the tool is inside it. Outside the simulation they can be seen through.
    void showChucks(const std::array<nc::Held, 2>& held, double length, bool section, int hit = -1, bool translucent = false);
    void showStockOutlines(const std::array<nc::Region, 2>& stocks, double length, const std::array<std::optional<nc::Box3>, 2>& boxes = {}); // thin lines, outside the simulation
    void lookAtSpindle(bool second); // the view follows along when the work changes spindle
    // The holder turns red where it is inside the stock.
    void showTool(const nc::Tool* tool, nc::Point tip, bool sub, double partLength, bool holderHit = false);
    // A tool that turns in the milling spindle. `hit` colours the holder red.
    void showMillingTool(const nc::Tool& tool, const nc::Frame& frame, nc::Point3 tip, bool sub, double partLength, bool hit = false);
    [[nodiscard]] std::size_t solidBlocks() const { return blocks_[0].size() + blocks_[1].size(); } // for tests
    [[nodiscard]] std::size_t solidFaces() const; // what is drawn of them
    void setPickMode(PickMode m);
    [[nodiscard]] PickMode pickMode() const { return mode_; }
    void setPickFor(PickFor f);
    void setAdding(bool on) { adding_ = on; } // the user wants every click to add
    // What can be picked at a place in the widget, the nearest first.
    [[nodiscard]] std::vector<Target> under(QPoint p);
    [[nodiscard]] const std::vector<Target>& rightClicked() const { return rightClicked_; }
    void choose(const std::vector<Target>& what, Choose how);
    void highlight(const std::vector<Target>& what, bool through = true); // as if the mouse were there, also behind the model
    bool nextUnder(bool back);           // goes to what is behind the thing under the mouse
    [[nodiscard]] bool manyUnder() const { return hover_.size() > 1; }
    [[nodiscard]] std::optional<Target> hovered() const { return hover_.empty() ? std::nullopt : std::optional(hover_[turn_]); }
    [[nodiscard]] std::shared_ptr<const nc::cad::PartMap> partMap(Uid body) const; // nothing when it is not shown
    [[nodiscard]] std::vector<gp_Dir> ways() const; // the planes to look for outlines in, the most important first
    std::function<QString(const Target&)> nameOf;   // shown at the mouse
    void setBodiesVisible(bool on) { bodiesVisible_ = on; }
    void setLabels(bool on) { labels_ = on; }
    void setView(const gp_Dir& eye, const gp_Dir& up);
    void lookAt(const nc::cad::Plane& p);
    void fitAll();                       // what is at the spindle that is worked on
    void fitBoth();
    void showOneSpindle(bool on);        // hides everything at the spindle that is not looked at
    void setMeeting(bool on);            // both spindles are at the same part, so both are shown
    [[nodiscard]] bool atSecond() const { return atSecond_; }
    [[nodiscard]] int drawings() const { return drawings_; } // how many times it was drawn, for tests
    [[nodiscard]] QString graphics() const;                  // the graphics card that draws, and its driver
    [[nodiscard]] QStringList cubeTexts() const;             // for tests: X+, Y+, Z+ and then the other sides
    [[nodiscard]] std::size_t chuckParts() const { return chucks_.size(); } // for tests
    [[nodiscard]] Bnd_Box chuckBox(std::size_t k) const { Bnd_Box b; chucks_[k]->BoundingBox(b); return b; }
    void zoom(double factor);
    void setDrawing(bool on);            // clicks give points in the active plane
    [[nodiscard]] bool drawing() const { return drawing_; }
    void setMeasuring(bool on) { measuring_ = on; } // clicks select what to measure; right-click and Esc end it
    // The dimension follows the mouse as it will look; nullopt removes it.
    void previewDimension(const std::optional<Dimension>& d);
    std::function<std::optional<Measure>(const Dimension&)> measureOf;
    std::function<QString(nc::Point)> coordinates; // shown at the mouse while drawing and measuring
    std::function<const nc::Element*(int)> elementOf;
    std::function<bool(QPoint)> overTrash;         // global position
    std::function<void()> beforeWay;               // before a point of a way is taken: what is typed in a form comes first
    // With Alt held down, or once after takeOnce(), a click reads something off a point, an edge or a face instead of selecting it.
    std::function<bool()> mayTake;                      // whether there is a field to fill in
    std::function<QString(const nc::cad::Reading&, bool second)> taking; // what the click would give, shown at the mouse
    void takeOnce();
    [[nodiscard]] bool takingOnce() const { return once_; }
    void endTaking() { once_ = false; setTaking(false); redraw(); }
    void setSnap(double grid) { grid_ = grid; }
    void setMulti(bool on) { multi_ = on; } // clicks add to the selection without Ctrl
    void setPreview(const std::vector<nc::Segment>& lines);
    // Possible answers to choose between; a click near one of them picks it.
    void setCandidates(const std::vector<nc::Element>& answers, const std::vector<bool>& chosen);
    // Machining markers on a shape, in the frame of the given spindle. An empty profile removes them.
    void setMarkers(const nc::Profile& shape, const nc::Markers& m, bool sub, double partLength, const OffsetChoice& offset = {}, const std::optional<nc::cad::Plane>& plane = {}); // in the lathe plane, or in the one a milling tool works in
    // The points of a way in and a way out that were chosen, in the frame of the given spindle. Each of them can be dragged.
    void setWays(const std::array<std::vector<nc::Point>, 2>& ways, bool sub, double secondZ);
    [[nodiscard]] QPoint wayHandle(bool out, int index) const; // for tests
    // The place on the shape with the markers that was right-clicked, on geometry or on the surface of a model.
    [[nodiscard]] std::optional<nc::Point> markerPlace() const { return place_; }

    struct Selection {
        std::vector<TopoDS_Shape> shapes;  // from solids; a model that is selected as a whole is one of them
        std::vector<Uid> owner;            // the model of each shape
        std::vector<Uid> bodies;
        std::vector<int> geometry;         // element ids, in the order they were clicked
        std::vector<int> dimensions;
        [[nodiscard]] bool empty() const { return shapes.empty() && bodies.empty() && geometry.empty() && dimensions.empty(); }
    };
    [[nodiscard]] Selection selection() const;
    void clearSelection();
    void select(const std::vector<int>& geometry, bool add = false);
    void selectBodies(const std::vector<Uid>& uids);
    bool saveImage(const QString& file, bool onWhite = false, bool everything = false); // `everything`: what fitAll() shows, and then the view is as it was
    [[nodiscard]] QString markerHint(QPoint p) const; // what the handle at a place does, or nothing
    [[nodiscard]] QPoint markerHandle(bool end, nc::MarkerGrip g) const; // for tests
    [[nodiscard]] std::optional<QPoint> otherArrow() const;
    [[nodiscard]] std::optional<QPoint> offsetCircle(Offset o) const { const auto i = circles_.find(o); return i == circles_.end() ? std::nullopt : std::optional(onScreen(markerAt(i->second))); } // for tests
    [[nodiscard]] QPoint onScreen(const gp_Pnt& p) const; // widget position, for tests

signals:
    void pointClicked(nc::Point p);
    void drawingFinished();
    void taken(const nc::cad::Reading& r, bool second); // `second`: read off something at the second spindle
    void deletePressed();
    void cursorMoved(nc::Point p);
    void selectionChanged();
    void pickModeChanged(PickMode m);
    void hoveredFor(bool on);            // the mouse has rested on something, or left it
    void elsewhereClicked(int id, bool twice); // geometry in a workgroup that is only shown
    void featureDoubleClicked(int id);
    void bodyDoubleClicked(int uid);
    void menuRequested(QPoint global);
    void candidatePicked(int index);
    void markersMoved(nc::Markers m);
    void wayMoved(bool out, int index, nc::Point from, nc::Point to);
    void directionClicked(); // the arrow of the other way
    void offsetClicked(Offset o);
    void dimensionMoved(int id, nc::Point at);
    void dimensionsDropped(const QList<int>& ids); // on the trash
    void filesDropped(const QStringList& files);

protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool event(QEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    void redraw(); // only when it is on the screen
    int drawings_{0};
    using Object = Handle(AIS_InteractiveObject);
    void init();
    void setSky(); // the colours of the theme behind everything
    void clear(std::vector<Object>& list);
    void detect(QPoint p);
    void setTaking(bool on);
    [[nodiscard]] std::optional<std::pair<nc::cad::Reading, bool>> readAt(QPoint p);
    void activate(const Object& o);
    [[nodiscard]] std::vector<Target> underPixel(QPoint px, std::size_t want);
    [[nodiscard]] std::optional<Target> unit(Uid body, const TopoDS_Shape& picked, const gp_Pnt& at) const; // what one click takes there
    [[nodiscard]] Handle(SelectMgr_EntityOwner) ownerOf(Uid body, const TopoDS_Shape& s);
    [[nodiscard]] bool isChosen(const Target& t);
    void hover(QPoint px);
    void showHover(const std::vector<Target>& what, bool through);
    void dropHover();
    void showChosen();                   // the edges of what is selected, seen through the model
    void widen(QPoint px, bool add, bool whole);
    [[nodiscard]] bool allInside(const TopoDS_Shape& s, const QRect& box) const;
    void chooseInside(QPoint a, QPoint b, bool add);
    int flatLayer_{0}, pathLayer_{0}, lineLayer_{0}; // the handles, over the toolpaths, over the line between the markers
    Handle(AIS_InteractiveObject) cube_;    // the directions, in the corner
    void nameCube(bool turns);
    void drawMarkers();
    void drawWays();
    void drawHandles(); // in the size they have on the screen
    [[nodiscard]] gp_Pnt wayAt(nc::Point p) const { return {p.x, 0, waySub_ ? waySecond_ - p.z : p.z}; }
    [[nodiscard]] std::optional<std::pair<bool, int>> wayPointAt(QPoint p) const;
    std::array<std::vector<nc::Point>, 2> ways_;
    std::pair<bool, int> heldWay_{};            // the one that is dragged; -1 when it went away meanwhile
    nc::Point heldFrom_{};                      // and where it was
    bool wayDragged_{false};                    // further than a click
    bool waySub_{false};
    double waySecond_{0};
    void drawDimensions(const State& s);
    void showDimension(const Dimension& d, const Measure& m, const nc::cad::Plane& plane, const Quantity_Color& c, std::vector<Object>& to);
    void colourDimensions();
    void dropDimensions(); // none of them is selected
    [[nodiscard]] int dimensionAt(QPoint px, bool lines) const;
    void showCoordinates(std::optional<nc::Point> p);
    Object label(const QString& text, const gp_Pnt& at, const Quantity_Color& c, double height);
    [[nodiscard]] QPoint pixel(QPointF p) const;
    [[nodiscard]] QPoint pixel(const gp_Pnt& p) const;
    [[nodiscard]] std::optional<nc::Point> inPlane(QPoint px, bool snap, const nc::cad::Plane& plane) const;
    [[nodiscard]] gp_Pnt markerAt(nc::Point p) const;

    Handle(V3d_Viewer) viewer_;
    Handle(V3d_View) view_;
    Handle(AIS_InteractiveContext) context_;
    struct Owners { TopTools_DataMapOfShapeInteger number; std::vector<Handle(SelectMgr_EntityOwner)> owner; };
    struct Shown { TopoDS_Shape shape; QString colour; Object object; mutable std::shared_ptr<const nc::cad::PartMap> map; std::map<int, Owners> owners; };
    std::map<Uid, Shown> bodies_;
    std::vector<Object> geometry_, paths_, preview_, candidates_, markers_, wayMarks_, dimensions_;
    std::map<int, TopoDS_Shape> geoShape_;
    std::map<const Standard_Transient*, int> bodyIndex_, geoIndex_;
    std::vector<int> picked_;           // geometry in click order
    std::vector<nc::Element> answers_;
    Object tool_, holder_;
    std::array<Object, 2> stock_;
    struct ShownStock { nc::Region stock; std::vector<nc::ThreadCut> threads; double length{0}; bool section{false}, translucent{false}; nc::Region finished; bool solid{false}; friend bool operator==(const ShownStock&, const ShownStock&) = default; };
    std::array<ShownStock, 2> shownStock_;
    struct Block { Object object; std::uint64_t stamp{0}; std::size_t faces{0}; }; // of a solid; only the changed ones are made again
    std::array<std::vector<Block>, 2> blocks_;
    void showSolid(std::size_t spindle, const nc::Solid& solid, bool renew, const SolidBlocks& made);
    void dropBlocks(std::size_t spindle);
    std::array<nc::Region, 2> finished_;
    std::array<nc::Comparison, 2> compared_;
    [[nodiscard]] std::optional<std::pair<gp_Pnt, double>> leftAt(QPoint p) const;
    void labelAt(const gp_Pnt& at, const QString& text);
    std::vector<Object> axes_, outlines_;
    bool simulating_{false}, atSecond_{false}, workAtSecond_{false};
    double secondZ_{0};
    bool one_{false}, meeting_{false};
    Handle(Graphic3d_ClipPlane) half_;
    void clip();
    std::vector<Object> chucks_;
    struct ShownChucks { std::array<nc::Held, 2> held; double length{0}; bool section{false}; int hit{-1}; bool translucent{false}; friend bool operator==(const ShownChucks&, const ShownChucks&) = default; } shownChucks_;
    Handle(AIS_RubberBand) band_;
    nc::cad::Plane plane_;
    std::vector<nc::Point> snaps_;
    struct ShownDim { Dimension d; Measure m; nc::cad::Plane plane; std::vector<Object> objects; };
    std::vector<ShownDim> dims_;        // the visible ones
    std::vector<int> dimPicked_;
    int wheel_{0};                      // what is left of the wheel; a touchpad sends it in small pieces
    int dragged_{0}, activePlane_{0};
    std::vector<Object> coordinate_;
    std::optional<nc::Point> moved_;
    nc::Profile markerShape_;
    nc::Markers marker_{}, grabbed_{};          // now, and when the mouse took hold of one
    std::array<nc::Point, 2> markerEnds_{};     // where they are drawn, also outside the shape
    OffsetChoice offset_;
    std::map<Offset, nc::Point> circles_;       // the middle of each circle
    [[nodiscard]] int dots(int n) const { return qRound(n * devicePixelRatioF()); } // the numbers in the code are for a screen at 100 %
    [[nodiscard]] double pixels(int n) const; // as a length in the workspace
    void setScale();
    void fitWindow();
    std::optional<nc::Point> place_;
    bool markerSub_{false};
    double markerLength_{0};
    std::optional<nc::cad::Plane> markerPlane_;
    [[nodiscard]] std::optional<nc::Point> onMarkers(QPoint px) const; // the place under the mouse, as the shape measures it
    enum class Drag { None, Start, End, Dimension, Circle, Turn, Way } drag_{Drag::None};
    struct Handle_ { Drag drag; nc::MarkerGrip grip; nc::Point at; int reach; };
    std::vector<Handle_> handles_;              // the squares, circles and arrows, the ones on top first
    nc::MarkerGrip grip_{};
    nc::Point gripOffset_;                      // from the handle to the marker it moves
    [[nodiscard]] const Handle_* handleAt(QPoint p) const;
    [[nodiscard]] bool endTurned() const;
    PickMode mode_{PickMode::Auto};
    PickFor for_{PickFor::Anything};
    std::vector<Target> hover_, rightClicked_; // under the mouse, the nearest first
    std::size_t turn_{0};                       // which of them, after Tab
    QPoint hoverAt_;
    QString hoverText_;
    std::vector<Target> hoverShown_;
    std::vector<Object> hoverObjects_, hoverLabel_, chosenEdges_;
    std::set<int> elsewhere_;                   // elements in workgroups that are only shown
    bool lathePlane_{true};
    QTimer rest_;
    QElapsedTimer widened_;                     // since a double click, for the third one
    QPoint widenedAt_;
    bool wasChosen_{false}, adding_{false}, overCube_{false};
    bool bodiesVisible_{true}, drawing_{false}, first_{true}, labels_{false}, multi_{false}, doubled_{false}, measuring_{false}, onWhite_{false};
    bool mayPan_{false}, panning_{false}, taking_{false}, once_{false}; // Ctrl was down when the left button was pressed; the picture is being moved with it
    double grid_{0.5};
    QPoint last_, pressed_;
};
