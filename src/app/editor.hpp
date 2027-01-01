// Built-in text editor, and launching of external editors.
#pragma once
#include <QMainWindow>
class QPlainTextEdit;

class Editor : public QMainWindow {
    Q_OBJECT
public:
    Editor(const QString& file, bool lua, QWidget* parent = nullptr);
    bool save();
    [[nodiscard]] QPlainTextEdit* text() const { return text_; }
signals:
    void saved(const QString& file);
protected:
    void closeEvent(QCloseEvent*) override;
private:
    bool read();
    void changedOutside();
    QString file_;
    QByteArray known_; // what was in the file when it was read or saved here
    bool crlf_{false};
    bool latin_{false}; // it is not UTF-8, so each byte is a letter
    class QFileSystemWatcher* watcher_;
    QPlainTextEdit* text_;
};

QString findChipHappens();
QString editorChoice(); // the setting; ChipHappens is the default when it is installed
// Start another program, or the one the computer has for a file or a folder. They do not get the graphics card NordCAM asked for.
bool startOutside(const QString& program, const QStringList& arguments);
bool openOutside(const QString& path);
// The main window is about to go, and its editors with it. False when one of them has something that must not be lost.
bool closeEditors(QWidget* parent);
// Opens the file in the editor chosen in the settings; returns an error text or nothing.
QString openInEditor(const QString& file, QWidget* parent);
