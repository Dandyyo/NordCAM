// Built-in text editor, and launching of external editors.
#pragma once
#include <QMainWindow>
class QPlainTextEdit;

class Editor : public QMainWindow {
    Q_OBJECT
public:
    Editor(const QString& file, bool lua, QWidget* parent = nullptr);
signals:
    void saved(const QString& file);
protected:
    void closeEvent(QCloseEvent*) override;
private:
    bool save();
    QString file_;
    bool crlf_{false};
    QPlainTextEdit* text_;
};

QString findChipHappens();
QString editorChoice(); // the setting; ChipHappens is the default when it is installed
// Start another program, or the one the computer has for a file or a folder. They do not get the graphics card NordCAM asked for.
bool startOutside(const QString& program, const QStringList& arguments);
bool openOutside(const QString& path);
// Opens the file in the editor chosen in the settings; returns an error text or nothing.
QString openInEditor(const QString& file, QWidget* parent);
