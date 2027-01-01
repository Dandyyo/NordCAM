// The small window that shows how far a long calculation has come.
#pragma once
#include "core/progress.hpp"
#include "palette.hpp"
#include <QElapsedTimer>
#include <QTimer>
#include <memory>

class QProgressBar;

// Something that takes time, as it is told to the user.
struct Underway {
    std::shared_ptr<const nc::Progress> progress; // without it nothing is going on
    QString title, what, detail;
};
// It opens by itself when there is some time left, and closes when the work is done. What is quick is never shown.
// It is in the way of nothing: the work goes on when it is closed, and so does the rest of the program.
class ProgressWindow : public Palette {
    Q_OBJECT
public:
    explicit ProgressWindow(QWidget* owner, QWidget* over); // it opens over the middle of that one
    std::function<Underway()> underway;
    int patience{400};             // ms before anything is said, and what there has to be left of it
    void follow();                 // something has begun or ended
signals:
    void moved(int percent);       // for as long as it takes some time
private:
    void tell(const Underway& now, int percent);
    QWidget* over_;
    QLabel *what_, *percent_, *detail_;
    QProgressBar* bar_;
    QTimer timer_;
    QElapsedTimer clock_;
    std::shared_ptr<const nc::Progress> seen_;
    bool unwanted_{false};         // it was closed, and stays so until the work is done or something else begins
};
