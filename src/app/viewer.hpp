// 3D workspace on top of the Open CASCADE viewer.
#pragma once
#include "document.hpp"
#include <AIS_InteractiveContext.hxx>
#include <AIS_Shape.hxx>
#include <AIS_Triangulation.hxx>
#include <QWidget>
#include <V3d_View.hxx>
#include <map>

enum class PickMode { Bodies, Faces, Edges, Points };

class Viewer : public QWidget {
    Q_OBJECT
public:
    explicit Viewer(QWidget* parent = nullptr);
    ~Viewer() override;
    QPaintEngine* paintEngine() const override { return nullptr; }

    void show(const State& s);
    void showPaths(const std::vector<nc::OperationResult>& results, const State& s, int selectedOperation);
    void showStock(const nc::Region& stock, bool section, bool translucent);
    void hideStock();
    void showTool(const nc::Tool* tool, nc::Point tip, bool sub, double partLength);
    void setPickMode(PickMode m);
    void setBodiesVisible(bool on);
    void setView(const gp_Dir& eye, const gp_Dir& up);
    void lookAt(const nc::cad::Plane& p);
    void fitAll();
    void setDrawing(bool on);            // clicks give points in the active plane
    void setSnap(double grid) { grid_ = grid; }

    struct Selection {
        std::vector<TopoDS_Shape> shapes;  // from solids
        std::vector<int> bodies;
        std::vector<int> geometry;         // indices in State::geometry
    };
    [[nodiscard]] Selection selection() const;
    void clearSelection();
    bool saveImage(const QString& file);

signals:
    void pointClicked(nc::Point p);
    void drawingFinished();
    void cursorMoved(nc::Point p, bool lathe);
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    void init();
    void clear(std::vector<Handle(AIS_InteractiveObject)>& list);
    void activate(const Handle(AIS_InteractiveObject)& o);
    [[nodiscard]] QPoint pixel(QPointF p) const;
    [[nodiscard]] std::optional<nc::Point> inPlane(QPoint px, bool snap) const;

    Handle(V3d_Viewer) viewer_;
    Handle(V3d_View) view_;
    Handle(AIS_InteractiveContext) context_;
    std::vector<Handle(AIS_InteractiveObject)> bodies_, geometry_, paths_;
    std::map<const Standard_Transient*, int> bodyIndex_, geoIndex_;
    Handle(AIS_InteractiveObject) stock_, tool_, axes_;
    const nc::Tool* shownTool_{nullptr};
    nc::cad::Plane plane_;
    std::vector<nc::Point> snaps_;
    PickMode mode_{PickMode::Faces};
    bool bodiesVisible_{true}, drawing_{false}, first_{true};
    double grid_{0.5};
    QPoint last_, pressed_;
};
