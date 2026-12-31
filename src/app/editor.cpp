#include "editor.hpp"
#include "graphics_card.hpp"
#include "theme.hpp"
#include <QAction>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
#include <QTextBlock>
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

Editor::Editor(const QString& file, bool lua, QWidget* parent) : QMainWindow(parent), file_(file), text_(new NumberedEdit) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(QFileInfo(file).fileName() + "[*]");
    text_->setFont(codeFont());
    text_->setLineWrapMode(QPlainTextEdit::NoWrap);
    new Highlighter(text_->document(), lua);
    setCentralWidget(text_);
    QFile f(file);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray bytes = f.readAll();
        crlf_ = bytes.contains("\r\n");
        text_->setPlainText(QString::fromUtf8(bytes));
    } else {
        statusBar()->showMessage(f.errorString());
    }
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
bool Editor::save() {
    QSaveFile f(file_);
    QString t = text_->toPlainText();
    if (crlf_) t.replace("\n", "\r\n");
    if (!f.open(QIODevice::WriteOnly) || f.write(t.toUtf8()) < 0 || !f.commit()) {
        QMessageBox::warning(this, tr("Editor"), f.errorString());
        return false;
    }
    text_->document()->setModified(false);
    emit saved(file_);
    return true;
}
void Editor::closeEvent(QCloseEvent* e) {
    if (!text_->document()->isModified()) return;
    const auto a = QMessageBox::question(this, tr("Editor"), tr("Save the changes?"), QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (a == QMessageBox::Cancel || (a == QMessageBox::Save && !save())) e->ignore();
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
