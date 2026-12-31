#include "progress_ui.hpp"
#include "theme.hpp"
#include <QApplication>
#include <QHBoxLayout>
#include <QProgressBar>

namespace { constexpr int kWidth = 340; }

ProgressWindow::ProgressWindow(QWidget* owner, QWidget* over) : Palette(tr("Calculating"), owner), over_(over) {
    what_ = new QLabel;
    setLook(what_, "heading");
    percent_ = new QLabel;
    setLook(percent_, "heading");
    detail_ = new QLabel;
    setLook(detail_, "dim");
    bar_ = new QProgressBar;
    bar_->setRange(0, 100);
    bar_->setTextVisible(false);
    bar_->setFixedWidth(kWidth);
    bar_->setAccessibleName(tr("How far it has come"));
    setBalloon(bar_, tr("<b>How far it has come</b><br>All operations are calculated again when something is changed. The time each of them takes is known from the last time, and guessed the first time. You can go on working meanwhile."));
    auto* line = new QHBoxLayout;
    line->addWidget(what_, 1);
    line->addWidget(percent_);
    body()->addLayout(line);
    body()->addWidget(bar_);
    body()->addWidget(detail_);
    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, &ProgressWindow::follow);
    connect(this, &Palette::closed, this, [this] { unwanted_ = seen_ != nullptr; });
}
void ProgressWindow::follow() {
    const Underway now = underway ? underway() : Underway{};
    if (!now.progress) {
        timer_.stop();
        seen_.reset();
        unwanted_ = false;
        hide();
        return;
    }
    if (now.progress != seen_) {
        if (now.title != windowTitle()) unwanted_ = false; // it was another kind of work that no one wanted to see
        setTitle(now.title);
        seen_ = now.progress;
        clock_.start();
        timer_.start();
    }
    const double done = seen_->done();
    const auto time = clock_.elapsed();
    const int percent = std::min(99, static_cast<int>(100 * done)); // all of it is when the answer is here
    if (time >= patience) emit moved(percent);
    if (isVisible()) return tell(now, percent);
    const bool nearly = static_cast<double>(time) * (1 - done) < patience * done;
    if (QApplication::activeModalWidget()) return; // not over a question that has to be answered first
    if (unwanted_ || time < patience || nearly || !over_->isVisible() || over_->window()->isMinimized()) return;
    tell(now, percent);
    adjustSize();
    place(over_->mapTo(parentWidget(), over_->rect().center()) - rect().center());
    open();
}
void ProgressWindow::tell(const Underway& now, int percent) {
    percent_->setText(QStringLiteral("%1 %").arg(percent));
    what_->setText(what_->fontMetrics().elidedText(now.what, Qt::ElideRight, kWidth - 60));
    detail_->setText(now.detail);
    detail_->setVisible(!now.detail.isEmpty());
    bar_->setValue(percent);
}
