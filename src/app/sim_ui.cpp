// The simulation in the window: the numbers that follow the tool, and the keys.
#include "app/mainwindow.hpp"
#include "app/palette.hpp"
#include "app/theme.hpp"
#include "app/units.hpp"
#include "core/milling.hpp"
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QKeyEvent>
#include <QLabel>
#include <QMenuBar>
#include <QSlider>
#include <QToolButton>
#include <algorithm>
#include <cmath>

using namespace nc;

// As on a clock, so that the numbers stay in their places while they run.
static QString onClock(double minutes) {
    const long s = std::lround(minutes * 60);
    const auto two = [](long v) { return QStringLiteral("%1").arg(v, 2, 10, QLatin1Char('0')); };
    return s >= 3600 ? QStringLiteral("%1:%2:%3").arg(s / 3600).arg(two(s % 3600 / 60), two(s % 60)) : QStringLiteral("%1:%2").arg(s / 60).arg(two(s % 60));
}

QString MainWindow::reachText(const Tool& tool, double least) {
    // How long the flutes of a drill are is not known, and the holder cannot be on them.
    return tool.milling() && least > 0 && upwards(least, inches()) <= tool.edgeLength - 0.99 ? tr("The tool reaches %1 out of the holder, and %2 is enough to go clear of the workpiece here.").arg(lenUnit(tool.edgeLength), upTo(least, inches())) : QString();
}

QHBoxLayout* MainWindow::numbersRow() {
    auto* row = new QHBoxLayout;
    for (QLabel** l : {&simNumbers_, &simTime_}) {
        *l = new QLabel;
        (*l)->setFont(codeFont());
        (*l)->setTextFormat(Qt::PlainText);
    }
    simNumbers_->setObjectName("simNumbers");
    simTime_->setObjectName("simTime");
    setBalloon(simNumbers_, tr("<b>Where the tool is</b><br>The programmed point with the signs of the NC program, to hold against the program and the screen of the machine. It is not the place where the edge touches the work. When milling it is in the plane of the operation, and when the C axis turns in the cut X is the distance from the centre line. Cycles of the machine are shown as the moves they make."));
    setBalloon(simTime_, tr("<b>The time in the program</b><br>How much has passed, and how long all of it takes. When only one operation is simulated, it is the time of that one. It is a guess: the machine needs time to speed up and slow down, and the time of a tool change comes from the machine definition (MDD)."));
    row->addWidget(simNumbers_, 1);
    row->addWidget(simTime_);
    return row;
}

void MainWindow::showNumbers(std::size_t i, double n) {
    if (playbackLength() == 0 || i >= job_.operations.size() || i >= results_.size()) { simNumbers_->clear(); simTime_->clear(); return; }
    const Operation& op = job_.operations[i];
    const OperationResult& r = results_[i];
    QString t;
    if (op.process != Process::Transfer) {
        const Readout at = readout(op, r.path, n, machine_.turns(), job_.cutterCentre);
        const int places = inches() ? 4 : 3;
        const auto place = [&](const QString& name, double mm) {
            const double v = mm * unitScale();
            return name + QString::number(std::abs(v) < 0.5 * std::pow(10, -places) ? 0.0 : v, 'f', places).rightJustified(9) + "  ";
        };
        const auto word = [](const QString& name, const QString& v, int width) { return (name + v).leftJustified(width + 2); };
        t = place(at.milling ? "X" : "X⌀", at.at.x) + (at.milling ? place("Y", at.at.y) : QString()) + place("Z", at.at.z);
        if (at.c) t += word("C", num(*at.c, 3) + "°", 9);
        t += word("F", at.feed > 0 ? num(at.feed * unitScale(), at.milling ? (inches() ? 2 : 1) : inches() ? 5 : 3) : "–", 7) + word("S", num(at.rpm, 0), 6);
        t += at.kind == MoveKind::Rapid ? "G0" : at.kind == MoveKind::Feed ? "G1" : at.kind == MoveKind::Arc ? (at.ccw ? "G3" : "G2") : op.threadCycle ? "" : "G32";
    }
    simNumbers_->setText(t);

    if (timesOf_ != static_cast<int>(i)) { moveTimes_ = moveTimes(op, r.path, machine_.rapid); timesOf_ = static_cast<int>(i); }
    double now = op.process == Process::Transfer ? r.cuttingTime * n / 2 : 0;
    if (!moveTimes_.empty()) {
        const auto k = std::min(static_cast<std::size_t>(n), moveTimes_.size());
        const double before = k ? moveTimes_[k - 1] : 0;
        now = before + (k < moveTimes_.size() ? (moveTimes_[k] - before) * (n - static_cast<double>(k)) : 0);
    }
    const auto first = onlyTile_ ? std::optional<Times>(Times{}) : times(i), all = onlyTile_ ? std::optional<Times>(Times{r.cuttingTime}) : times();
    simTime_->setText(first && all ? onClock(first->all() + now) + " / " + onClock(all->all()) : QString());
}

// ---- The keys --------------------------------------------------------------------------------
void MainWindow::step(int by) {
    playButton_->setChecked(false);
    // Backwards from inside a move it goes to the start of that one.
    const int now = slider_->value(), to = std::clamp(by < 0 && played_ > now + 1e-6 ? now : now + by, slider_->minimum(), slider_->maximum());
    if (to != now) return slider_->setValue(to);
    played_ = to;
    playOn();
}
void MainWindow::toOperation(bool next) {
    int n = 0;
    for (std::size_t i = 0; i < results_.size(); ++i) {
        if (next) { n += static_cast<int>(steps(i)); if (n > slider_->value()) break; }
        else if (steps(i) > 0 && startOf(i) < slider_->value()) n = startOf(i);
    }
    setPlayback(n);
}
bool MainWindow::simKey(const QWidget* at, const QKeyEvent* k) {
    if (!sim_->isVisible() || QApplication::activeModalWidget() || QApplication::activePopupWidget()) return false;
    // The other palettes have their own use for the keys, but not when nothing in them has the focus. A key that the one with
    // the focus did not want comes to what is around it, and is not for the simulation then.
    const QWidget* focus = at->window()->focusWidget();
    if (at->window() != this && at->window() != sim_ && (focus || !qobject_cast<const Palette*>(at))) return false;
    if (focus && at != focus && at->isAncestorOf(focus)) return false;
    if (k->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    if (at->testAttribute(Qt::WA_InputMethodEnabled) || qobject_cast<const QComboBox*>(at) || qobject_cast<const QAbstractSpinBox*>(at) || qobject_cast<const QAbstractItemView*>(at) || qobject_cast<const QMenuBar*>(at)) return false;
    switch (k->key()) {
    case Qt::Key_Space: if (!k->isAutoRepeat()) playButton_->toggle(); return true;
    case Qt::Key_Plus: speed_->setValue(speed_->value() + 4); return true;
    case Qt::Key_Minus: speed_->setValue(speed_->value() - 4); return true;
    case Qt::Key_Right: step(1); return true;
    case Qt::Key_Left: step(-1); return true;
    case Qt::Key_PageDown:
    case Qt::Key_PageUp:
        if (qobject_cast<const QAbstractScrollArea*>(at)) return false; // the list scrolls
        toOperation(k->key() == Qt::Key_PageDown);
        return true;
    case Qt::Key_Home: setPlayback(slider_->minimum()); return true;
    case Qt::Key_End: setPlayback(slider_->maximum()); return true;
    default: return false;
    }
}
