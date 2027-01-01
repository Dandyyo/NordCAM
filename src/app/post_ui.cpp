// Posting: the palette, the program files, and whether a program is older than the part.
#include "mainwindow.hpp"
#include "editor.hpp"
#include "icons.hpp"
#include "part_files.hpp"
#include "theme.hpp"
#include "units.hpp"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGuiApplication>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QtConcurrentRun>
#include <algorithm>

using namespace nc;

namespace {
// What the program has in it, to be found again later.
Posted about(const Job& job, const PostResult& r) {
    Posted p;
    p.date = QString::fromStdString(job.date);
    p.version = QString::fromStdString(job.version);
    p.name = QString::fromStdString(job.file);
    p.excerpt = !job.excerpt.empty();
    p.sum = sumOfText(r.text);
    p.start = sumOfText(r.parts.front());
    p.end = sumOfText(r.parts.back() + r.frame);
    for (std::size_t i = 0; i < job.operations.size(); ++i) if (!job.operations[i].off) p.operations.emplace_back(job.operations[i].tile, sumOfText(r.parts[i + 1]));
    return p;
}
PartVersion::Kind kindOf(const QString& file) {
    const ProgramFile now = programFile(file);
    return now == ProgramFile::Changed ? PartVersion::Changed : now == ProgramFile::Unknown ? PartVersion::Unknown : PartVersion::Ours;
}
QString listed(const std::vector<int>& tiles) {
    QStringList t;
    for (const int n : tiles) t << QString::number(n);
    if (t.size() > 8) t = t.first(8) << "…";
    return t.join(", ");
}
} // namespace

void MainWindow::buildPost() {
    post_ = new Palette(tr("Post"), this, true);
    post_->place({330, 170});
    auto* form = new QFormLayout;
    postChoice_ = new QComboBox;
    postChoice_->setObjectName("postChoice");
    postFile_ = new QLineEdit;
    postFile_->setObjectName("postFile");
    postFile_->setMinimumWidth(320);
    auto* browse = new QPushButton(tr("Browse…"));
    connect(browse, &QPushButton::clicked, this, [this] { if (const QString f = askProgram(postFile_->text(), false); !f.isEmpty()) chooseProgram(f); });
    connect(postFile_, &QLineEdit::textEdited, this, &MainWindow::chooseProgram);
    connect(postFile_, &QLineEdit::editingFinished, this, [this] { if (postFile_->text().isEmpty()) chooseProgram({}); }); // back to the one that is suggested
    postWhich_ = new QComboBox;
    postWhich_->setObjectName("postWhich");
    postWhich_->addItems({tr("All operations"), tr("Selected operations")});
    postSend_ = new QCheckBox(tr("Also copy to the folder of the machine"));
    postSend_->setObjectName("postSend");
    form->addRow(tr("Post processor"), postChoice_);
    postState_ = new QLabel;
    postState_->setObjectName("postState");
    postState_->setWordWrap(true);
    form->addRow(tr("Program file"), rowWidget({postFile_, browse}));
    form->addRow(QString(), postState_);
    form->addRow(tr("Output"), postWhich_);
    form->addRow(postSend_);
    post_->body()->addLayout(form);
    postOff_ = new QLabel;
    postOff_->setObjectName("postOff");
    postOff_->setWordWrap(true);
    postOff_->hide();
    setLook(postOff_, "warning");
    post_->body()->addWidget(postOff_);
    postNotes_ = new ScrolledText(170);
    postNotes_->setObjectName("postNotes");
    connect(postNotes_->findChild<QLabel*>(), &QLabel::linkActivated, this, &MainWindow::showNoted);
    connect(postWhich_, &QComboBox::currentIndexChanged, this, [this] { postSome_.reset(); });
    for (const auto& again : {&MainWindow::showPostNotes, &MainWindow::showProgram}) connect(postWhich_, &QComboBox::currentIndexChanged, this, again);
    connect(operations_, &TileList::selectionChanged, this, [this] {
        postSome_.reset(); // the name was for the ones that were selected
        showPostNotes();
        showProgram();
    });
    post_->body()->addWidget(postNotes_);
    postText_ = new QPlainTextEdit;
    postText_->setReadOnly(true);
    postText_->setFont(codeFont());
    postText_->setMinimumHeight(260);
    postText_->setPlaceholderText(tr("The program is shown here."));
    post_->body()->addWidget(postText_, 1);
    auto* row = new QHBoxLayout;
    const auto button = [&](const QString& t, auto f) { auto* b = new QPushButton(t); connect(b, &QPushButton::clicked, this, f); row->addWidget(b); return b; };
    button(tr("Make the program"), [this] {
        if (postFile_->text().isEmpty()) return error(tr("Choose the program file first."));
        post(postFile_->text(), postWhich_->currentIndex() == 1);
    });
    postEarlier_ = button(tr("Earlier programs…"), [this] { earlierPrograms(); });
    postEarlier_->setObjectName("earlierPrograms");
    postOpen_ = button(tr("Open in editor"), [this] { edit(postFile_->text()); });
    postOpen_->setObjectName("postOpen");
    postPrint_ = button(tr("Print…"), [this] { QPrinter p; QPrintDialog d(&p, this); if (d.exec() == QDialog::Accepted) postText_->print(&p); });
    button(tr("Edit the post processor…"), [this] {
        const QString f = postDir() + "/" + doc_.state().setup.post;
        if (!QFile::exists(f)) return error(tr("Could not read the post processor: %1").arg(QDir::toNativeSeparators(f)));
        edit(f);
    });
    postPrint_->setObjectName("postPrint");
    post_->body()->addLayout(row);
    connect(postChoice_, &QComboBox::textActivated, this, [this](const QString& t) { doc_.edit(tr("Post processor"), [&](State& s) { s.setup.post = t; }); });
    connect(post_, &Palette::visibilityChanged, this, [this](bool on) {
        if (!on) return;
        commitForms();
        fillPost();
        checkLater_.start(); // the post or the settings may be others than last time
    });
    // The program or the post may have been changed in an editor.
    connect(qApp, &QGuiApplication::focusWindowChanged, this, [this](const QWindow* to) { if (to) checkLater_.start(); });
    checkLater_.setSingleShot(true);
    checkLater_.setInterval(700); // when the part has been left alone for a moment
    connect(&checkLater_, &QTimer::timeout, this, &MainWindow::checkProgram);
    connect(&checker_, &QFutureWatcherBase::finished, this, [this] {
        const Checked c = checker_.result();
        if (lastProgram() == c.then) checked_ = c; // else another part has been opened, or the program was made again
        if (!checkLater_.isActive() && !waiting_) stale_ = false;
        showProgram();
    });
}
void MainWindow::showPostNotes() {
    const State& s = doc_.state();
    const auto chosen = postWhich_->currentIndex() == 1 ? std::optional(operations_->selection()) : std::nullopt;
    const auto counts = [&](const Operation& o) { return !o.off && (!chosen || std::ranges::contains(*chosen, o.tile)); };
    postNotes_->setVisible(std::ranges::any_of(s.operations, counts));
    if (waiting_ || results_.size() != s.operations.size()) return postNotes_->setText(tr("Calculating") + "…");
    // What is said of several operations comes once.
    struct Note { bool red; QString text; std::vector<int> tiles; std::map<int, double> moves; };
    std::vector<Note> notes;
    QStringList holders, own, free;
    std::set<int> tools;
    for (std::size_t i = 0; i < s.operations.size(); ++i) {
        const Operation& o = s.operations[i];
        if (!counts(o)) continue;
        const QString n = QString::number(o.tile);
        const auto note = [&](bool red, const QString& text, std::optional<double> move = {}) {
            auto at = std::ranges::find_if(notes, [&](const Note& k) { return k.red == red && k.text == text; });
            if (at == notes.end()) at = notes.insert(notes.end(), {red, text, {}, {}});
            if (at->tiles.empty() || at->tiles.back() != o.tile) at->tiles.push_back(o.tile);
            if (move) at->moves.emplace(o.tile, *move); // the first place
        };
        if (results_[i].outdated) note(false, tr("Outdated: an operation before it, or something around it, has changed after it was calculated. It is calculated again before the program is made."));
        if (!results_[i].error.empty()) note(true, coreText(results_[i].error));
        for (const Problem& p : results_[i].problems) note(true, coreText(p), p.move >= 0 && steps(i) > 0 ? std::optional(std::clamp(p.move, 0.001, static_cast<double>(steps(i)))) : std::nullopt);
        for (const auto& p : results_[i].path.notes) note(false, coreText(p));
        if (o.process == Process::Code || !o.textBefore.empty() || !o.textAfter.empty()) own << n;
        if (usesTool(o.process) && o.toolId >= 0 && o.toolId < static_cast<int>(s.tools.size())) if (const Tool& t = s.tools[static_cast<std::size_t>(o.toolId)]; t.holderShape().empty() && tools.insert(t.number).second) holders << "T" + QString::number(t.number);
        if (machine_.turns() && usesTool(o.process)) if (const std::size_t k = o.side == Side::Sub ? 1 : 0; !s.setup.chucking[k].on) if (const QString name = k ? tr("the chuck on the second spindle") : tr("the chuck on the main spindle"); !free.contains(name)) free << name;
    }
    std::ranges::stable_partition(notes, &Note::red); // what is wrong comes first
    const auto triangle = [](const QColor& c) { return QStringLiteral("<span style='color:%1'>▲</span> ").arg(c.name()); };
    QStringList lines;
    for (const Note& k : notes) {
        QStringList numbers; // each of them goes to the operation, and a problem to its place in the simulation too
        for (const QString& part : rangesOf(k.tiles).split('_')) {
            const auto move = k.moves.find(part.section('-', 0, 0).toInt());
            numbers << QStringLiteral("<a href='%1%2' style='color:%3'>%1</a>").arg(part, move == k.moves.end() ? QString() : QStringLiteral(":%1").arg(move->second, 0, 'f', 6), theme().accent.name());
        }
        lines << triangle(k.red ? theme().error : theme().warn) + tr("Operation %1: %2").arg(numbers.join(", "), k.text.toHtmlEscaped());
    }
    if (lines.isEmpty()) lines << tr("No operation has a warning.");
    if (!holders.isEmpty()) free << tr("the holder of %1").arg(holders.join(", "));
    if (!own.isEmpty()) free << tr("your own G-code in operation %1").arg(own.join(", "));
    if (!free.isEmpty()) lines << triangle(theme().warn) + tr("Not checked: %1.").arg(free.join(", ").toHtmlEscaped()); // a collision there would not be found
    postNotes_->setText(lines.join("<br>"));
    post_->grow();
}
// "4-14", or "4:12.5" with the place of the problem in that operation.
void MainWindow::showNoted(const QString& link) {
    const QString tiles = link.section(':', 0, 0), move = link.section(':', 1);
    const int first = tiles.section('-', 0, 0).toInt(), last = tiles.section('-', -1).toInt(), i = operationAt(first);
    if (i < 0) return;
    std::set<int> these;
    for (const Operation& o : doc_.state().operations) if (o.tile >= first && o.tile <= last && !o.off) these.insert(o.tile);
    if (postWhich_->currentIndex() == 0) operations_->select(these); // else the selection is what goes in the program
    operations_->reveal(first);
    if (!move.isEmpty()) showProblem({static_cast<std::size_t>(i), move.toDouble()});
}

// ---- The program file ----------------------------------------------------------------------------------
// The name is suggested before the post is run, so the ending is read from the line in the file.
QString MainWindow::programEnding() const {
    static const QRegularExpression line(R"re(^\s*extension\s*=\s*["'](\w+)["'])re", QRegularExpression::MultilineOption);
    QFile f(postDir() + "/" + doc_.state().setup.post);
    const auto m = line.match(f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString());
    return "." + (m.hasMatch() ? m.captured(1) : QStringLiteral("EIA"));
}
QString MainWindow::askProgram(const QString& now, bool copy) {
    const QFileInfo i(now);
    const bool there = i.isAbsolute() && i.dir().exists();
    QString filter = tr("NC programs (*.EIA *.nc *.txt);;All files (*)");
    if (const QString e = programEnding(); !filter.contains("*" + e, Qt::CaseInsensitive)) filter.replace("(*.EIA", "(*" + e + " *.EIA");
    return askFile(true, tr("Save the NC program"), filter, now.isEmpty() ? doc_.state().setup.name + programEnding() : i.fileName(), there ? i.path() : QString(), !copy);
}
std::pair<std::vector<int>, bool> MainWindow::toPost(bool selectedOnly) const {
    std::vector<int> tiles;
    std::size_t active = 0;
    for (const Operation& o : doc_.state().operations) {
        if (o.off) continue;
        ++active;
        if (!selectedOnly || operations_->selection().contains(o.tile)) tiles.push_back(o.tile);
    }
    return {tiles, tiles.size() == active};
}
void MainWindow::chooseProgram(const std::optional<QString>& file) {
    (toPost(postWhich_->currentIndex() == 1).second ? postAll_ : postSome_) = file;
    showProgram();
}
// Where it was written the last time, or beside the part with its name.
QString MainWindow::suggestedProgram() const {
    if (const auto last = lastProgram(); last && QFileInfo(last->file).dir().exists()) return last->file;
    return (doc_.path.isEmpty() ? QSettings().value("folder", QDir::homePath()).toString() : QFileInfo(doc_.path).path()) + "/" + fileName(doc_.state().setup.name + programEnding());
}
void MainWindow::fillPost() {
    // A post can have been copied into the folder after the window was built, and one that is not here is shown all the same.
    const QString chosen = doc_.state().setup.post;
    QStringList posts = QDir(postDir()).entryList({"*.lua"}, QDir::Files), shown;
    if (!posts.contains(chosen)) posts << chosen;
    for (int i = 0; i < postChoice_->count(); ++i) shown << postChoice_->itemText(i);
    if (shown != posts) { postChoice_->clear(); postChoice_->addItems(posts); }
    postChoice_->setCurrentText(chosen);
    const QString folder = QSettings().value("sendFolder").toString();
    postSend_->setEnabled(!folder.isEmpty());
    postSend_->setToolTip((folder.isEmpty() ? tr("Choose the folder of the machine under File > Preferences first.") : tr("It is copied to %1").arg(QDir::toNativeSeparators(folder))).toHtmlEscaped());
    setBalloon(postSend_, "<b>" + postSend_->text() + "</b><br>" + postSend_->toolTip());
    showProgram();
}
// The name of the file, and what there is to know about it. Some of the operations get a file of their own.
void MainWindow::showProgram() {
    const bool old = checked_ && checked_->changes.any();
    postAction_->setIcon(old ? markedIcon("post") : uiIcon("post"));
    postAction_->setToolTip(postAction_->whatsThis() + (old ? "<p>" + tr("The part has been changed since the program was made.") : QString()));
    if (report_->isVisible()) report_->refresh();
    if (!post_->isVisible()) return;
    const auto [tiles, whole] = toPost(postWhich_->currentIndex() == 1);
    const QString all = postAll_ ? *postAll_ : suggestedProgram(), file = whole ? all : postSome_ ? *postSome_ : excerptName(all, tiles);
    if (postFile_->text() != file) postFile_->setText(file);
    postEarlier_->setEnabled(!programVersions(file).empty());
    showText(file);
    const auto known = postedTo(file);
    const QString when = known ? whenText(known->at) : QString();
    bool look = true;
    QStringList text;
    switch (programFile(file)) {
    case ProgramFile::None: look = false; break;
    case ProgramFile::Unknown: text << tr("The file is there from before, and NordCAM does not know where it comes from."); break;
    case ProgramFile::Changed: text << tr("The program was made %1, and the file has been changed after that.").arg(when); break;
    case ProgramFile::Same: text << tr("The program was made %1.").arg(when); look = false; break;
    }
    if (!text.isEmpty() && fromAnotherPart(known)) {
        text << (known->part.isEmpty() ? tr("It was made from a part that was not saved.") : tr("It was made from another part: %1.").arg(QDir::toNativeSeparators(known->part)));
        look = true;
    }
    if (!text.isEmpty() && known && known == lastProgram()) {
        if (stale_) text << tr("Checking whether the part has been changed…");
        else if (checked_ && checked_->then == *known) {
            const ProgramChanges& c = checked_->changes;
            QStringList what;
            if (!c.changed.empty()) what << tr("operation %1").arg(listed(c.changed));
            if (!c.gone.empty()) what << tr("operation %1 is gone").arg(listed(c.gone));
            if (c.rest) what << tr("the first or the last lines");
            if (c.numbers) what << tr("the numbers of the operations");
            if (c.broken) text << tr("No program can be made from the part as it is now.") + (what.isEmpty() ? QString() : " " + tr("Look at %1.").arg(what.join("; ")));
            else text << (c.any() ? tr("The part has been changed since then: %1. Make the program again.").arg(what.join("; ")) : tr("Nothing has changed in the part since then."));
            if (const QString now = QCoreApplication::applicationVersion(); c.any() && !c.broken && known->version != now) text << tr("The program was made with NordCAM %1, and this is %2. That can be the reason too.").arg(known->version, now);
            look = look || c.any();
        }
    }
    postState_->setVisible(!text.isEmpty());
    postState_->setText(text.join(" "));
    setLook(postState_, look ? "warning" : "dim");
    post_->grow();
}
// The text is always that of the file whose name is above it. It is read again only when the file is another one than last time.
void MainWindow::showText(const QString& file) {
    const QFileInfo i(file);
    const bool there = !file.isEmpty() && i.isFile();
    if (const TextOf now{there ? file : QString(), there ? i.lastModified() : QDateTime(), there ? i.size() : 0}; now != textOf_) {
        textOf_ = now;
        QFile f(file);
        const QByteArray all = there && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        postText_->setPlainText(all.isValidUtf8() ? QString::fromUtf8(all) : QString::fromLatin1(all)); // older programs have letters from Windows
    }
    postOpen_->setEnabled(there);
    postPrint_->setEnabled(!postText_->document()->isEmpty());
}
std::optional<Posted> MainWindow::lastProgram() const {
    if (!doc_.path.isEmpty()) return lastProgramOf(doc_.path);
    for (auto p = doc_.posted.rbegin(); p != doc_.posted.rend(); ++p) if (!p->excerpt && !p->copy && postedTo(p->file) == *p) return *p;
    return {};
}
bool MainWindow::fromAnotherPart(const std::optional<Posted>& p) const {
    if (!p) return false;
    if (p->part.isEmpty() || doc_.path.isEmpty()) return !std::ranges::contains(doc_.posted, *p);
    return !sameFile(p->part, doc_.path);
}

void MainWindow::edit(const QString& file) {
    error(openInEditor(file, this));
    for (const auto* e : findChildren<Editor*>(Qt::FindDirectChildrenOnly)) connect(e, &Editor::saved, this, &MainWindow::fileChanged, Qt::UniqueConnection);
}
void MainWindow::fileChanged() {
    showProgram();
    checkLater_.start();
}

// Makes the program once more beside the window, and compares it with what was written.
void MainWindow::checkAgain() {
    stale_ = true;
    checkLater_.start();
}
void MainWindow::checkProgram() {
    if (waiting_) return; // it comes again with the new paths
    if (checker_.isRunning()) { checkLater_.start(); return; }
    const auto done = [this](std::optional<Checked> c) { checked_ = std::move(c); stale_ = false; showProgram(); };
    const auto last = lastProgram();
    const State& s = doc_.state();
    if (!last || results_.size() != s.operations.size()) return done({});
    ProgramChanges broken;
    broken.broken = true;
    for (std::size_t i = 0; i < results_.size(); ++i) if (!s.operations[i].off && !results_[i].error.empty()) broken.changed.push_back(s.operations[i].tile);
    if (const auto old = outdated(); broken.changed.empty() && !old.empty()) { // what the program would be is not known before they are calculated
        ProgramChanges c;
        c.changed = old;
        return done(Checked{*last, c});
    }
    QFile f(postDir() + "/" + s.setup.post);
    if (!broken.changed.empty() || toPost(false).first.empty() || !f.open(QIODevice::ReadOnly)) return done(Checked{*last, broken});
    Job job = programJob();
    job.date = last->date.toStdString(); // these are not the part
    job.version = last->version.toStdString();
    job.file = last->name.toStdString();
    checker_.setFuture(QtConcurrent::run([job = std::move(job), results = results_, source = f.readAll().toStdString(), name = s.setup.post.toStdString(), then = *last, broken]() -> Checked {
        const auto r = runPost(source, name, job, results);
        return {then, r ? changesSince(then, about(job, *r)) : broken};
    }));
}

// ---- Post --------------------------------------------------------------------------------------------
Job MainWindow::programJob() const {
    Job job = job_;
    job.machine = machine_;
    job.comments = QSettings().value("comments", true).toBool();
    job.file = QFileInfo(doc_.path).fileName().toStdString();
    job.revision = doc_.state().setup.info.revision.toStdString();
    job.date = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm").toStdString();
    job.version = QCoreApplication::applicationVersion().toStdString();
    return job;
}
std::optional<std::pair<PostResult, Posted>> MainWindow::program(bool selectedOnly) {
    waitForCalculation();
    if (const QString old = rangesOf(outdated()).replace("_", ", "); !old.isEmpty()) { // an old path never ends up in a program
        QMessageBox box(QMessageBox::Question, "NordCAM", tr("Operations that are outdated: %1").arg(old), QMessageBox::Cancel, this);
        box.setObjectName("outdated");
        box.setInformativeText(tr("They have to be calculated again before a program can be made, because something before them or around them has changed."));
        auto* go = box.addButton(tr("Calculate and go on"), QMessageBox::AcceptRole);
        box.setDefaultButton(go);
        box.exec();
        if (box.clickedButton() != go) return {};
        waitForPaths();
    }
    Job job = programJob();
    std::vector<OperationResult> results = results_;
    if (selectedOnly) {
        if (const auto [tiles, whole] = toPost(true); !whole) job.excerpt = rangesOf(tiles).replace("_", ", ").toStdString();
        job.operations.clear();
        results.clear();
        for (std::size_t i = 0; i < job_.operations.size(); ++i) if (operations_->selection().contains(job_.operations[i].tile)) { job.operations.push_back(job_.operations[i]); results.push_back(results_[i]); }
    }
    if (results.empty()) { error(tr("There are no operations to post.")); return {}; }
    if (std::ranges::all_of(job.operations, &Operation::off)) { error(tr("The operations are deactivated, so there is nothing to post.")); return {}; }
    QStringList bad;
    for (std::size_t i = 0; i < results.size(); ++i) {
        if (!results[i].error.empty()) { error(tr("Operation %1 has no toolpath: %2").arg(job.operations[i].tile).arg(coreText(results[i].error))); return {}; }
        for (const auto& p : results[i].problems) bad << tr("Operation %1: %2").arg(job.operations[i].tile).arg(coreText(p));
    }
    if (!bad.isEmpty() && QMessageBox::warning(this, "NordCAM", bad.join("\n") + "\n\n" + tr("Post anyway?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return {};
    QFile f(postDir() + "/" + doc_.state().setup.post);
    if (!f.open(QIODevice::ReadOnly)) { error(tr("Could not read the post processor: %1").arg(f.errorString())); return {}; }
    const Wait wait;
    auto r = runPost(f.readAll().toStdString(), doc_.state().setup.post.toStdString(), job, results);
    if (!r) {
        const QString e = QString::fromStdString(r.error()), missing = "The coolant is not in the machine definition (MDD): ";
        error(e.startsWith(missing) ? tr("The coolant is not in the machine definition (MDD): %1").arg(e.mid(missing.size())) : coreText(r.error()));
        return {};
    }
    Posted p = about(job, *r);
    p.part = doc_.path;
    return std::pair(std::move(*r), std::move(p));
}
// Writes the program. What is there from before is replaced without a question only when it is as NordCAM made it, from this
// part. It is kept among the earlier programs all the same. Gives the name it got, or nothing.
QString MainWindow::writeProgram(QString file, const std::string& text, Posted made, bool copy) {
    for (;;) {
        const ProgramFile now = programFile(file);
        const auto known = postedTo(file);
        const bool other = fromAnotherPart(known);
        if (now == ProgramFile::None || (now == ProgramFile::Same && !other)) break;
        const QString name = QDir::toNativeSeparators(file);
        QMessageBox box(QMessageBox::Warning, "NordCAM", now == ProgramFile::Unknown ? tr("%1 is there from before, and NordCAM does not know where it comes from.").arg(name)
            : now == ProgramFile::Changed ? tr("%1 was made %2, and has been changed after that.").arg(name, whenText(known->at))
            : known->part.isEmpty() ? tr("%1 was made from a part that was not saved.").arg(name) : tr("%1 was made from another part: %2.").arg(name, QDir::toNativeSeparators(known->part)), QMessageBox::NoButton, this);
        box.setInformativeText(tr("If you replace it, the one from before is kept under Earlier programs."));
        auto* replace = box.addButton(tr("Replace"), QMessageBox::DestructiveRole);
        auto* rename = box.addButton(tr("New name…"), QMessageBox::ActionRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() == rename) {
            const QString f = askProgram(file, copy);
            if (f.isEmpty()) return {};
            file = f;
            continue;
        }
        if (box.clickedButton() != replace) return {};
        break;
    }
    const PartVersion::Kind kind = kindOf(file);
    const bool ours = kind == PartVersion::Ours;
    const auto before = postedTo(file);
    const bool again = ours && before && before->saysTheSame(made); // the date is not worth an earlier program
    if (!again && !keepVersion(file, kind) && !ours
        && QMessageBox::warning(this, "NordCAM", tr("The program from before could not be kept. Replace it anyway?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return {};
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(text.data(), static_cast<qint64>(text.size())) < 0 || !out.commit()) { error(QDir::toNativeSeparators(file) + "\n" + out.errorString()); return {}; }
    made.file = file;
    made.at = QDateTime::currentDateTime();
    made.copy = copy;
    rememberPosted(made);
    if (const auto p = postedTo(file); p && made.part.isEmpty()) doc_.posted.push_back(*p);
    return file;
}
bool MainWindow::post(const QString& file, bool selectedOnly) {
    const auto made = program(selectedOnly);
    if (!made) return false;
    const auto& [r, what] = *made;
    const QString written = writeProgram(file, r.text, what);
    if (written.isEmpty()) return false;
    textOf_ = {}; // some disks have a clock that is too coarse to tell two programs apart
    if (written != file) (what.excerpt ? postSome_ : postAll_) = written;
    statusBar()->showMessage(tr("Saved %1").arg(QDir::toNativeSeparators(written)), 5000);
    bool sent = true;
    if (const QString folder = QSettings().value("sendFolder").toString(); postSend_->isChecked() && !folder.isEmpty())
        if (const QString copy = folder + "/" + QFileInfo(written).fileName(); QFileInfo(copy) != QFileInfo(written)) {
            const QString to = writeProgram(copy, r.text, what, true);
            sent = !to.isEmpty() && QFileInfo(QFileInfo(to).path()) == QFileInfo(folder);
        }
    if (!sent) statusBar()->showMessage(tr("Saved %1, but not in the folder of the machine").arg(QDir::toNativeSeparators(written)));
    if (const auto last = lastProgram(); last && last->sum == what.sum) { // this is the part as it is now
        checked_ = Checked{*last, {}};
        stale_ = false;
    } else checkAgain();
    showProgram();
    return sent;
}
// Those of the file, and what somebody has changed in the one in the folder of the machine.
std::vector<PartVersion> MainWindow::programVersions(const QString& file) const {
    auto all = versionsOf(file);
    if (const QString folder = QSettings().value("sendFolder").toString(); !file.isEmpty() && !folder.isEmpty())
        if (const QString copy = folder + "/" + QFileInfo(file).fileName(); !samePath(copy, file))
            for (PartVersion& v : versionsOf(copy)) if (v.kind != PartVersion::Ours) { v.note = tr("in the folder of the machine"); all.push_back(v); }
    for (PartVersion& v : all) if (v.kind != PartVersion::Ours) v.note = (v.kind == PartVersion::Changed ? tr("changed by hand") : tr("not made by NordCAM here")) + (v.note.isEmpty() ? QString() : ", " + v.note);
    std::ranges::stable_sort(all, std::greater{}, &PartVersion::saved);
    return all;
}
void MainWindow::earlierPrograms() {
    const QString file = postFile_->text();
    auto* text = new QPlainTextEdit;
    text->setReadOnly(true);
    text->setFont(codeFont());
    text->setMinimumSize(420, 420);
    text->setAccessibleName(tr("The program"));
    const auto read = [](const QString& f) { QFile in(f); return in.open(QIODevice::ReadOnly) ? in.readAll() : QByteArray(); };
    const auto chosen = chooseVersion(this, tr("Earlier programs in %1").arg(QFileInfo(file).fileName()), tr("The program as it was before each time NordCAM wrote something else in the file. The one you put back takes the place of the one that is there now, which is then kept here."),
        programVersions(file), text, [&](const QString& f) { text->setPlainText(QString::fromUtf8(read(f))); }, tr("Put back"));
    if (chosen) putBack(chosen->of, chosen->file);
}
bool MainWindow::putBack(const QString& file, const QString& earlier) {
    QFile in(earlier);
    if (!in.open(QIODevice::ReadOnly)) { error(tr("Could not read %1").arg(QDir::toNativeSeparators(earlier))); return false; }
    const QByteArray all = in.readAll();
    in.close();
    if (!keepVersion(file, kindOf(file)) && QMessageBox::warning(this, "NordCAM", tr("The program from before could not be kept. Replace it anyway?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return false;
    QSaveFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(all) < 0 || !out.commit()) { error(QDir::toNativeSeparators(file) + "\n" + out.errorString()); return false; }
    if (const auto p = postedTo(file); p && programFile(file) == ProgramFile::Same) rememberPosted(*p); // now it is the last one again
    textOf_ = {};
    checkAgain();
    showProgram();
    return true;
}
