#include "include/ui/app/dialog_zapret.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextCursor>
#include <QUrl>
#include <QVBoxLayout>

#include <windows.h>

#include "include/global/Configs.hpp"
#include "include/sys/windows/guihelper.h"

DialogZapret::DialogZapret(QWidget *parent)
    : QDialog(parent), settings(QDir(Configs::GetBasePath()).filePath("4throne-zapret.ini"), QSettings::IniFormat) {
    setWindowTitle(tr("zapret / zapret2"));

    profiles = new QComboBox(this);
    profiles->addItem(QStringLiteral("zapret"));
    profiles->addItem(QStringLiteral("zapret2"));
    executable = new QLineEdit(this);
    arguments = new QLineEdit(this);
    browse = new QPushButton(tr("Browse…"), this);
    status = new QLabel(tr("Stopped"), this);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    output = new QPlainTextEdit(this);
    output->setReadOnly(true);
    output->setMaximumBlockCount(400);
    output->setAccessibleName(tr("zapret process output"));
    output->setPlaceholderText(tr("Process messages appear here after start."));

    auto *pathRow = new QHBoxLayout;
    pathRow->addWidget(executable, 1);
    pathRow->addWidget(browse);
    auto *form = new QFormLayout;
    form->addRow(tr("&Engine"), profiles);
    auto *executableLabel = new QLabel(tr("&Executable"), this);
    executableLabel->setBuddy(executable);
    form->addRow(executableLabel, pathRow);
    form->addRow(tr("&Arguments"), arguments);
    arguments->setToolTip(tr("Enter the arguments from your zapret strategy. Quote paths containing spaces."));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto *download = buttons->addButton(tr("Get zapret for Windows"), QDialogButtonBox::ActionRole);
    startButton = buttons->addButton(tr("Start"), QDialogButtonBox::ActionRole);
    stopButton = buttons->addButton(tr("Stop"), QDialogButtonBox::ActionRole);
    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(status);
    layout->addWidget(output, 1);
    layout->addWidget(buttons);
    resize(fontMetrics().averageCharWidth() * 82, fontMetrics().lineSpacing() * 18);

    profileIndex = qBound(0, settings.value("selected", 0).toInt(), 1);
    profiles->setCurrentIndex(profileIndex);
    loadProfile();

    connect(profiles, &QComboBox::currentIndexChanged, this, [this](int index) {
        saveProfile();
        profileIndex = index;
        settings.setValue("selected", index);
        loadProfile();
        status->setText(tr("Stopped"));
        refreshControls();
    });
    connect(browse, &QPushButton::clicked, this, &DialogZapret::chooseExecutable);
    connect(startButton, &QPushButton::clicked, this, &DialogZapret::start);
    connect(stopButton, &QPushButton::clicked, this, &DialogZapret::stop);
    connect(download, &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/bol-van/zapret-win-bundle")));
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(this, &QDialog::finished, this, [this] { saveProfile(); });

    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *args) { args->flags |= CREATE_NO_WINDOW; });
    connect(&process, &QProcess::stateChanged, this, &DialogZapret::refreshControls);
    connect(&process, &QProcess::started, this, [this] { status->setText(tr("Running %1").arg(executableName())); });
    connect(&process, &QProcess::readyReadStandardOutput, this, [this] {
        auto cursor = QTextCursor(output->document());
        cursor.movePosition(QTextCursor::End);
        cursor.insertText(QString::fromLocal8Bit(process.readAllStandardOutput().right(65536)));
        output->verticalScrollBar()->setValue(output->verticalScrollBar()->maximum());
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) status->setText(tr("Could not start %1. %2").arg(executableName(), process.errorString()));
    });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        if (stopping || (exit == QProcess::NormalExit && code == 0)) status->setText(tr("Stopped"));
        else status->setText(tr("%1 exited with code %2. See the process output below.").arg(executableName()).arg(code));
        stopping = false;
    });
    refreshControls();
}

QString DialogZapret::executableName() const {
    return profileIndex == 0 ? QStringLiteral("winws.exe") : QStringLiteral("winws2.exe");
}

void DialogZapret::loadProfile() {
    const auto key = profiles->itemText(profileIndex);
    const auto saved = settings.value(key + "/executable").toString();
    const auto bundled = QDir(QCoreApplication::applicationDirPath()).filePath(key + '/' + executableName());
    executable->setText(QDir::toNativeSeparators(saved.isEmpty() && QFileInfo::exists(bundled) ? bundled : saved));
    executable->setPlaceholderText(executableName());
    arguments->setText(settings.value(key + "/arguments").toString());
}

bool DialogZapret::saveProfile() {
    const auto key = profiles->itemText(profileIndex);
    settings.setValue(key + "/executable", QDir::fromNativeSeparators(executable->text().trimmed()));
    settings.setValue(key + "/arguments", arguments->text().trimmed());
    settings.sync();
    if (settings.status() == QSettings::NoError) return true;
    status->setText(tr("Could not save zapret settings."));
    return false;
}

void DialogZapret::chooseExecutable() {
    const auto path = QFileDialog::getOpenFileName(this, tr("Select %1").arg(executableName()), executable->text(), executableName());
    if (!path.isEmpty()) executable->setText(QDir::toNativeSeparators(path));
}

void DialogZapret::start() {
    const QFileInfo program(executable->text().trimmed());
    if (!program.isAbsolute() || !program.isFile() || program.fileName().compare(executableName(), Qt::CaseInsensitive) != 0) {
        status->setText(tr("Select a valid %1 file from the extracted Windows bundle.").arg(executableName()));
        executable->setFocus();
        return;
    }
    const auto args = QProcess::splitCommand(arguments->text());
    if (args.isEmpty()) {
        status->setText(tr("Enter the arguments for your zapret strategy."));
        arguments->setFocus();
        return;
    }
    if (!saveProfile()) return;
    if (!Windows_IsInAdmin()) {
        emit restartElevatedRequested();
        return;
    }

    output->clear();
    status->setText(tr("Starting %1…").arg(executableName()));
    process.setWorkingDirectory(program.absolutePath());
    process.start(program.absoluteFilePath(), args, QIODevice::ReadOnly);
}

void DialogZapret::stop() {
    if (process.state() == QProcess::NotRunning) return;
    stopping = true;
    status->setText(tr("Stopping %1…").arg(executableName()));
    process.kill();
    process.waitForFinished(2000);
}

void DialogZapret::refreshControls() {
    const bool idle = process.state() == QProcess::NotRunning;
    profiles->setEnabled(idle);
    executable->setEnabled(idle);
    arguments->setEnabled(idle);
    browse->setEnabled(idle);
    startButton->setText(Windows_IsInAdmin() ? tr("Start") : tr("Restart as administrator"));
    startButton->setEnabled(idle);
    stopButton->setEnabled(!idle);
}
