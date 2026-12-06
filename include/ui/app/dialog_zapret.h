#pragma once

#include <QDialog>
#include <QProcess>
#include <QSettings>

class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

class DialogZapret : public QDialog {
    Q_OBJECT

public:
    explicit DialogZapret(QWidget *parent = nullptr);
    void stop();

signals:
    void restartElevatedRequested();

private:
    QString executableName() const;
    void loadProfile();
    bool saveProfile();
    void chooseExecutable();
    void start();
    void refreshControls();

    QSettings settings;
    QProcess process;
    int profileIndex = 0;
    bool stopping = false;
    QComboBox *profiles;
    QLineEdit *executable;
    QLineEdit *arguments;
    QLabel *status;
    QPlainTextEdit *output;
    QPushButton *browse;
    QPushButton *startButton;
    QPushButton *stopButton;
};
