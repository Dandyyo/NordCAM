// The open part: solids, geometry, coordinate systems, tools and operations,
// with undo by immutable snapshots.
#pragma once
#include "cad/shapes.hpp"
#include "core/simulate.hpp"
#include <QObject>
#include <memory>

// Id of a model; stays the same when the model is moved or changed.
using Uid = int;
struct Body {
    Uid uid{0};
    QString name;
    TopoDS_Shape shape;
    bool visible{true};
};
struct GeoItem {
    nc::Segment seg;            // a point when both ends are equal
    int plane{0};
    int group{0};
    [[nodiscard]] bool isPoint() const { return !seg.center && nc::distance(seg.a, seg.b) < 1e-7; }
};
struct Workgroup { QString name; bool visible{true}; };
// The stock and the finished part can each come from a workgroup or a model.
enum class Source { None, Cylinder, Workgroup, Model };
struct Setup {                  // the "document control" values
    QString name{"PART"};
    int programNumber{1};
    double stockDiameter{100};
    double stockBore{0};
    double faceAllowance{2};
    double backAllowance{30};
    double partLength{100};
    QString post{"mazak-integrex-i450hs.lua"};
};
struct State {
    Setup setup;
    std::vector<Body> bodies;
    std::vector<GeoItem> geometry;
    std::vector<nc::cad::Plane> planes{nc::cad::Plane{}};
    int activePlane{0};
    std::vector<Workgroup> groups{{QStringLiteral("1"), true}};
    int activeGroup{0};
    int nextUid{1};
    Source partFrom{Source::None}, stockFrom{Source::Cylinder};
    int partId{0}, stockId{0};  // workgroup index or model uid
    nc::Region part;            // turned outline used for toolpaths
    std::vector<nc::Segment> partArcs;
    nc::Region stock;           // empty when the stock is the cylinder

    void addBody(const QString& name, const TopoDS_Shape& s) { bodies.push_back({nextUid++, name, s, true}); }
    [[nodiscard]] const Body* body(Uid uid) const;
    void removeBody(Uid uid);
    void removeGroup(int index);
    // Recalculates the outlines after their sources changed; returns an error or nothing.
    std::string refreshPart();
    std::string refreshStock();
    void refreshGroups(); // cheap; keeps outlines from workgroups live
    // Moves geometry; a move out of its plane gives it a coordinate system of its own.
    void transformGeometry(const std::vector<int>& items, const gp_Trsf& t, bool copy);
    std::vector<nc::Tool> tools;
    std::vector<nc::Operation> operations;
    [[nodiscard]] nc::Job job() const;
};

class Document : public QObject {
    Q_OBJECT
public:
    explicit Document(QObject* parent = nullptr);
    [[nodiscard]] const State& state() const { return *history_[at_]; }
    // Applies an edit as one undo step.
    template <class F> void edit(const QString& what, F&& change) {
        auto next = std::make_shared<State>(state());
        change(*next);
        next->refreshGroups();
        push(what, std::move(next));
    }
    void undo();
    void redo();
    [[nodiscard]] bool canUndo() const { return at_ > 0; }
    [[nodiscard]] bool canRedo() const { return at_ + 1 < history_.size(); }
    [[nodiscard]] QString undoText() const { return canUndo() ? names_[at_] : QString(); }
    [[nodiscard]] QString redoText() const { return canRedo() ? names_[at_ + 1] : QString(); }
    [[nodiscard]] bool modified() const { return history_[at_] != saved_; }

    void reset();
    QString save(const QString& file); // empty on success, else an error text
    QString load(const QString& file);
    QString path;

signals:
    void changed();

private:
    void push(const QString& what, std::shared_ptr<const State> next);
    std::vector<std::shared_ptr<const State>> history_;
    std::vector<QString> names_;
    std::size_t at_{0};
    std::shared_ptr<const State> saved_;
};

struct Outline { nc::Region region; std::vector<nc::Segment> arcs; };
// Closed outline of a workgroup in the lathe plane; open ends are closed to the centre line.
nc::cad::Result<Outline> groupOutline(const State& s, int group);
std::vector<nc::Profile> closedToAxis(std::vector<nc::Profile> loops);

std::vector<nc::Tool> defaultTools();
QString coreText(const std::string& s); // translated message from the core
