#include "editor.hpp"
#include "graphics_card.hpp"
#include "part_files.hpp"
#include "posted.hpp"
#include "theme.hpp"
#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QFontDatabase>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStatusBar>
#include <QSyntaxHighlighter>
#include <QScrollBar>
#include <QTextBlock>
#include <QTimer>
#include <QToolBar>
#include <QUrl>
#include <algorithm>

namespace {
class Highlighter : public QSyntaxHighlighter {
public:
    Highlighter(QTextDocument* d, bool lua) : QSyntaxHighlighter(d) {
        const auto rule = [this](const char* re, QColor c, bool bold = false) { QTextCharFormat f; f.setForeground(c); if (bold) f.setFontWeight(QFont::Bold); rules_.append({QRegularExpression(re), f}); };
        // Words, codes, numbers, comments and what is less important.
        const bool dark = theme().dark;
        const QColor word = dark ? "#6cb6ff" : "#0046aa", code = dark ? "#e58bd0" : "#a01e6e", number = dark ? "#f0b36a" : "#a05a00", comment = dark ? "#7fcf96" : "#007d3c", quiet = theme().dim;
        if (lua) {
            rule(R"(\b(return|function|end|local|if|then|else|elseif|for|in|do|while|not|and|or|nil|true|false)\b)", word, true);
            rule(R"(\{[^{}]*\})", code, true);
            rule(R"("[^"]*")", comment);
            rule(R"(--.*$)", quiet);
        } else {
            rule(R"(G\d+(\.\d+)?)", word, true);
            rule(R"(M\d+)", code, true);
            rule(R"([TSF]\d*\.?\d+)", number);
            rule(R"(^N\d+)", quiet);
            rule(R"(\([^)]*\))", comment);
        }
    }
    void highlightBlock(const QString& text) override {
        for (const auto& [re, f] : rules_)
            for (auto it = re.globalMatch(text); it.hasNext();) { const auto m = it.next(); setFormat(static_cast<int>(m.capturedStart()), static_cast<int>(m.capturedLength()), f); }
    }
private:
    QList<std::pair<QRegularExpression, QTextCharFormat>> rules_;
};

class NumberedEdit : public QPlainTextEdit {
public:
    NumberedEdit() : side_(new Side(this)) {
        connect(this, &QPlainTextEdit::updateRequest, this, [this](const QRect& r, int dy) { if (dy) side_->scroll(0, dy); else side_->update(0, r.y(), side_->width(), r.height()); });
        connect(this, &QPlainTextEdit::blockCountChanged, this, [this] { margins(); });
        margins();
    }
protected:
    void resizeEvent(QResizeEvent* e) override { QPlainTextEdit::resizeEvent(e); margins(); }
private:
    struct Side : QWidget {
        explicit Side(NumberedEdit* e) : QWidget(e), edit(e) {}
        void paintEvent(QPaintEvent*) override { edit->paintNumbers(); }
        NumberedEdit* edit;
    };
    void margins() {
        const int w = fontMetrics().horizontalAdvance('9') * (static_cast<int>(QString::number(blockCount()).size()) + 2);
        setViewportMargins(w, 0, 0, 0);
        const QRect r = contentsRect();
        side_->setGeometry(r.left(), r.top(), w, r.height());
    }
    void paintNumbers() {
        QPainter p(side_);
        p.fillRect(side_->rect(), palette().alternateBase());
        p.setPen(palette().placeholderText().color());
        for (QTextBlock b = firstVisibleBlock(); b.isValid(); b = b.next()) {
            const QRectF r = blockBoundingGeometry(b).translated(contentOffset());
            if (r.top() > side_->height()) break;
            p.drawText(0, qRound(r.top()), side_->width() - 6, fontMetrics().height(), Qt::AlignRight, QString::number(b.blockNumber() + 1));
        }
    }
    Side* side_;
};
} // namespace

Editor::Editor(const QString& file, bool lua, QWidget* parent) : QMainWindow(parent), file_(file), watcher_(new QFileSystemWatcher(this)), text_(new NumberedEdit) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QFileInfo(file).fileName() + "[*]");
    text_->setFont(codeFont());
    text_->setLineWrapMode(QPlainTextEdit::NoWrap);
    new Highlighter(text_->document(), lua);
    setCentralWidget(text_);
    read();
    // Files are often replaced by a new one instead of being written in, and there is nothing there for a moment.
    watcher_->addPath(file);
    connect(watcher_, &QFileSystemWatcher::fileChanged, this, [this] { QTimer::singleShot(200, this, &Editor::changedOutside); });
    auto* bar = addToolBar(tr("Editor"));
    bar->setMovable(false);
    auto* save = bar->addAction(tr("Save"), QKeySequence::Save, this, [this] { this->save(); });
    save->setEnabled(false);
    bar->addAction(tr("Undo"), text_, &QPlainTextEdit::undo);
    bar->addAction(tr("Redo"), text_, &QPlainTextEdit::redo);
    bar->addAction(tr("Find…"), QKeySequence::Find, this, [this] {
        bool ok = false;
        const QString what = QInputDialog::getText(this, tr("Find"), tr("Text"), QLineEdit::Normal, text_->textCursor().selectedText(), &ok);
        if (!ok || what.isEmpty() || text_->find(what)) return;
        text_->moveCursor(QTextCursor::Start);
        if (!text_->find(what)) statusBar()->showMessage(tr("Not found"), 3000);
    });
    connect(text_->document(), &QTextDocument::modificationChanged, this, [this, save](bool m) { setWindowModified(m); save->setEnabled(m); });
    resize(760, 820);
}
bool Editor::read() {
    QFile f(file_);
    if (!f.open(QIODevice::ReadOnly)) { statusBar()->showMessage(f.errorString()); return false; }
    known_ = f.readAll();
    crlf_ = known_.contains("\r\n");
    latin_ = !known_.isValidUtf8(); // older programs, with letters from Windows
    text_->setPlainText(latin_ ? QString::fromLatin1(known_) : QString::fromUtf8(known_));
    text_->document()->setModified(false);
    return true;
}
// NordCAM has made the program again, or another program has saved it.
void Editor::changedOutside() {
    if (!QFile::exists(file_)) return;
    if (!watcher_->files().contains(file_)) watcher_->addPath(file_);
    QFile f(file_);
    if (!f.open(QIODevice::ReadOnly) || f.readAll() == known_) return;
    f.close();
    if (text_->document()->isModified()) { statusBar()->showMessage(tr("The file has been changed by something else. What you have written here is not saved.")); return; }
    const int line = text_->textCursor().blockNumber(), top = text_->verticalScrollBar()->value();
    if (!read()) return;
    QTextCursor at(text_->document()->findBlockByNumber(std::min(line, text_->blockCount() - 1)));
    text_->setTextCursor(at);
    text_->verticalScrollBar()->setValue(top);
    statusBar()->showMessage(tr("The file has been changed by something else, and is read again."), 8000);
}
bool Editor::save() {
    if (QFile now(file_); now.open(QIODevice::ReadOnly) && now.readAll() != known_) {
        QMessageBox box(QMessageBox::Warning, tr("Editor"), tr("%1 has been changed by something else since it was opened here.").arg(QFileInfo(file_).fileName()), QMessageBox::NoButton, this);
        auto* over = box.addButton(tr("Save over it"), QMessageBox::DestructiveRole);
        auto* again = box.addButton(tr("Read it again"), QMessageBox::ActionRole);
        box.setDefaultButton(box.addButton(QMessageBox::Cancel));
        box.exec();
        if (box.clickedButton() == again) { read(); return false; }
        if (box.clickedButton() != over) return false;
    }
    if (const ProgramFile now = programFile(file_); now == ProgramFile::Same || now == ProgramFile::Changed) keepVersion(file_, now == ProgramFile::Changed ? PartVersion::Changed : PartVersion::Ours);
    QSaveFile f(file_);
    QString t = text_->toPlainText();
    if (crlf_) t.replace("\n", "\r\n");
    const QByteArray bytes = latin_ ? t.toLatin1() : t.toUtf8();
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) < 0 || !f.commit()) {
        QMessageBox::warning(this, tr("Editor"), f.errorString());
        return false;
    }
    known_ = bytes;
    text_->document()->setModified(false);
    emit saved(file_);
    return true;
}
void Editor::closeEvent(QCloseEvent* e) {
    if (!text_->document()->isModified()) return;
    const auto a = QMessageBox::question(this, tr("Editor"), tr("Save the changes?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (a != QMessageBox::Discard && (a != QMessageBox::Save || !save())) e->ignore();
}

bool closeEditors(QWidget* parent) {
    for (auto* e : parent->findChildren<Editor*>(Qt::FindDirectChildrenOnly)) if (e->isVisible() && !e->close()) return false;
    return true;
}

QString findChipHappens() {
    if (const QString p = QStandardPaths::findExecutable("chiphappens"); !p.isEmpty()) return p;
    // The newest release in the usual places; file names carry the version.
    QFileInfoList found;
    for (const QString& dir : {QDir::homePath() + "/Applications", QDir::homePath() + "/nc-editor/ut", QCoreApplication::applicationDirPath(), QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)})
#ifdef _WIN32
        found += QDir(dir).entryInfoList({"ChipHappens*.exe"}, QDir::Files);
#else
        found += QDir(dir).entryInfoList({"ChipHappens*.AppImage"}, QDir::Files);
#endif
    if (found.isEmpty()) return {};
    return std::ranges::max_element(found, {}, [](const QFileInfo& f) { return f.lastModified(); })->filePath();
}

QString editorChoice() { return QSettings().value("editor", findChipHappens().isEmpty() ? "builtin" : "chiphappens").toString(); }

bool startOutside(const QString& program, const QStringList& arguments) {
    QProcess p;
    auto environment = QProcessEnvironment::systemEnvironment();
    for (const char* name : fastCardVariables()) environment.remove(name);
    p.setProcessEnvironment(environment);
    p.setProgram(program);
    p.setArguments(arguments);
    return p.startDetached();
}
bool openOutside(const QString& path) {
    if (!fastCardVariables().empty() && startOutside("xdg-open", {path})) return true;
    return QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

QString openInEditor(const QString& file, QWidget* parent) {
    const QSettings s;
    // ChipHappens is for NC code; post processor files open in the built-in editor instead.
    const QString choice = file.endsWith(".lua") && editorChoice() == "chiphappens" ? "builtin" : editorChoice();
    if (choice == "system") return openOutside(file) ? QString() : Editor::tr("No program is set up for this file type.");
    if (choice == "chiphappens" || choice == "custom") {
        const QString command = choice == "custom" ? s.value("customEditor").toString() : s.value("chiphappens", findChipHappens()).toString();
        // A plain path may contain spaces; otherwise split it like a command line.
        QStringList parts = QFileInfo::exists(command) ? QStringList{command} : QProcess::splitCommand(command);
        if (parts.isEmpty()) return Editor::tr("Choose the editor under Settings first.");
        const QString program = parts.takeFirst();
        if (parts.filter("{file}").isEmpty()) parts << file; else parts.replaceInStrings("{file}", file);
        return startOutside(program, parts) ? QString() : Editor::tr("Could not start %1.").arg(program);
    }
    auto* e = new Editor(file, file.endsWith(".lua"), parent);
    e->show();
    return {};
}
