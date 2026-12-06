#include "include/ui/mainwindow.h"
#include "NkrVersion.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QThread>
#include <QUrl>
#include <array>
#include <optional>

#include "include/api/RPC.h"
#include "include/api/remote/Server.hpp"
#include "include/configs/generate.h"
#include "include/engine/EditLocks.h"
#include "include/engine/EngineHost.h"
#include "include/engine/Lifecycle.h"
#include "include/engine/ThreadCheck.h"
#include "include/engine/app/ExitController.h"
#include "include/engine/connection/ConnectionManager.h"
#include "include/engine/services/Dashboard.h"
#include "include/engine/services/RouteService.h"
#include "include/engine/supervisor/CoreSupervisor.h"
#include "include/global/Configs.hpp"
#include "include/global/HTTPRequestHelper.hpp"
#include "include/global/LocalNetwork.hpp"
#include "include/global/Logger.hpp"
#include "include/scanner/ScanManager.h"
#include "include/sys/HostPresence.hpp"
#include "include/sys/KillSwitch.hpp"
#include "include/sys/SystemProxy.hpp"
#include "include/ui/mainWindow/MainWindowInternal.h"

#include "include/ui/app/dialog_update.h"
#include "include/ui/group/dialog_manage_groups.h"
#include "include/ui/setting/dialog_basic_settings.h"
#include "include/ui/setting/dialog_integration.h"
#include "include/ui/setting/dialog_manage_routes.h"
#include "include/ui/setting/dialog_otp_manager.h"
#include "include/ui/setting/dialog_preset_settings.h"
#include "include/ui/setting/dialog_vpn_settings.h"
#include "include/ui/setting/RawRouteItem.h"
#include "include/ui/setting/RouteItem.h"
#include "include/database/RoutesRepo.h"

#ifdef Q_OS_WIN
#include "3rdparty/WinCommander.hpp"
#include "include/sys/CoreElevation.hpp"
#include "include/sys/windows/guihelper.h"
#include "include/sys/windows/WinVersion.h"
#include "include/ui/app/dialog_zapret.h"
#endif

#ifdef Q_OS_WIN
void MainWindow::showZapret() {
    if (!m_zapretDialog) {
        m_zapretDialog = new DialogZapret(this);
        connect(m_zapretDialog, &DialogZapret::restartElevatedRequested, this, [this] {
            exitController()->requestExit(ExitReason::RestartElevated, false);
        });
    }
    m_zapretDialog->show();
    m_zapretDialog->raise();
    m_zapretDialog->activateWindow();
}
#endif

void MainWindow::on_menu_basic_settings_triggered() {
    USE_DIALOG(DialogBasicSettings)
}

void MainWindow::on_menu_manage_groups_triggered() {
    USE_DIALOG(DialogManageGroups)
}

void MainWindow::on_menu_routing_settings_triggered() {
    if (dialog_is_using) return;
    setDialogInUse(true);
    auto dialog = new DialogManageRoutes(this);
    connect(dialog, &QDialog::finished, this, [=,this] {
        dialog->deleteLater();
        setDialogInUse(false);
    });
    dialog->show();
}

void MainWindow::openRouteProfileEditor(int routeId) {
    // Also keeps the routing dialog from saving its stale copy over this edit.
    if (dialog_is_using) return;
    const auto profile = Configs::dataManager->routesRepo->GetRouteProfile(routeId);
    if (profile == nullptr) return;
    setDialogInUse(true);

    const auto onSaved = [](const std::shared_ptr<Configs::RouteProfile>& chain) {
        if (const auto error = Engine::RouteService::Save(chain)) MW_show_log(error->message);
    };
    QDialog* editor;
    if (profile->isRaw) {
        auto* raw = new RawRouteItem(this, profile);
        connect(raw, &RawRouteItem::settingsChanged, this, onSaved);
        editor = raw;
    } else {
        auto* item = new RouteItem(this, profile);
        connect(item, &RouteItem::settingsChanged, this, onSaved);
        editor = item;
    }
    // The API must not edit what this editor saves back on OK.
    auto routeLock = std::make_shared<Engine::EditLock>(Engine::EditTarget::Routes, routeId);
    connect(editor, &QDialog::finished, this, [this, editor, routeLock]() mutable {
        routeLock.reset();
        editor->deleteLater();
        setDialogInUse(false);
    });
    editor->setWindowModality(Qt::ApplicationModal);
    editor->show();
}

void MainWindow::on_menu_vpn_settings_triggered() {
    USE_DIALOG(DialogVPNSettings)
}

void MainWindow::on_menu_preset_settings_triggered() {
    USE_DIALOG(DialogPresetSettings)
}

void MainWindow::on_menu_otp_manager_triggered() {
    USE_DIALOG(DialogOtpManager)
}

void MainWindow::on_menu_integration_settings_triggered() {
    if (dialog_is_using) return;
    setDialogInUse(true);
    auto dialog = new DialogIntegration(this, getActionsForShortcut());
    connect(dialog, &QDialog::finished, this, [=,this]
    {
        dialog->deleteLater();
        setDialogInUse(false);
    });
    dialog->show();
}

void MainWindow::saveWindowState() {
    auto* settings = Configs::dataManager->settingsRepo.get();

    settings->mainWindowGeometry = this->saveGeometry().toBase64(QByteArray::Base64Encoding);
    if (!isMaximized()) {
        auto news = QString("%1x%2").arg(size().width()).arg(size().height());
        if (settings->mw_size != news) settings->mw_size = news;
    }
    settings->splitter_state = ui->splitter->saveState().toBase64();
}

void MainWindow::on_commitDataRequest() {
    saveWindowState();
    exitController()->persistSessionState();
}

void MainWindow::on_menu_exit_triggered() {
    // A teardown already running quits on its own; a second request would cut its nested waits short.
    if (Configs::dataManager->settingsRepo->prepare_exit || exitController()->exitInProgress()) return;
    exitController()->setExitInProgress(true);
    // A request made during the teardown below may overwrite exit_reason.
    const auto reason = exit_reason;
    const bool unattended = m_exitUnattended;
    const bool restart = reason == ExitReason::Restart || reason == ExitReason::RestartWithTun ||
                         reason == ExitReason::RestartElevated;
    const auto program = QApplication::applicationFilePath();
    QStringList arguments;
    if (restart) {
        arguments = LaunchArgs_WithoutPayload(Configs::dataManager->settingsRepo->argv);
        if (arguments.length() > 0) {
            arguments.removeFirst();
            arguments.removeAll("-tray");
            arguments.removeAll("-flag_restart_tun_on");
        }
        if (reason == ExitReason::RestartWithTun) arguments << "-flag_restart_tun_on";
        if (unattended && m_exitKeepTray) arguments << "-tray";
    }

    bool relaunched = false;
#ifdef Q_OS_WIN
    if (reason == ExitReason::RestartWithTun || reason == ExitReason::RestartElevated) {
        // Asked before the teardown so a declined UAC prompt leaves this instance running; the new one waits for this pid to exit.
        const auto elevatedArguments = arguments + QStringList{QString("-wait_pid=%1").arg(QCoreApplication::applicationPid())};
        const bool launched = WinCommander::runProcessElevated(program, elevatedArguments, QApplication::applicationDirPath(), 1, false) == 0;
        if (!launched) {
            exitController()->setExitInProgress(false);
            exit_reason = ExitReason::None;
            MW_show_log(tr("Restart as administrator was cancelled, Throne keeps running"));
            return;
        }
        relaunched = true;
    }
    if (reason == ExitReason::RunUpdater && !Windows_IsInAdmin() && !Sys::CoreElevation::InstallDirWritable()) {
        // This Throne cannot replace its own files: the elevated helper starts the updater once this process has exited.
        const int code = Sys::CoreElevation::RunUpdater(Configs::GetBasePath() + "/Throne.zip", QCoreApplication::applicationPid());
        if (code != Sys::CoreElevation::HelperOk) {
            exitController()->setExitInProgress(false);
            exit_reason = ExitReason::None;
            if (code == -1) {
                MW_show_log(tr("The update was cancelled, Throne keeps running"));
            } else {
                MessageBoxWarning(QObject::tr("Update"), Sys::CoreElevation::ResultText(code));
            }
            return;
        }
        relaunched = true;
    }
    if (m_zapretDialog) m_zapretDialog->stop();
#endif

    Engine::host()->shutdown(!unattended);
    if (reason == ExitReason::RunUpdater && !relaunched) {
        QDir::setCurrent(QApplication::applicationDirPath());
#ifdef Q_OS_WIN
        QFile::copy("./updater.exe", "./updater.old");
        QProcess::startDetached("./updater.old", QStringList{});
#else
        QProcess::startDetached("./updater", QStringList{});
#endif
    } else if (restart && !relaunched) {
        QDir::setCurrent(QApplication::applicationDirPath());
        // Until this process exits it holds the data dir lock and still answers on the instance socket.
        arguments << QString("-wait_pid=%1").arg(QCoreApplication::applicationPid());
        QProcess::startDetached(program, arguments);
    }
    QCoreApplication::quit();
}

void MainWindow::request_unattended_exit(ExitReason reason) {
    if (Configs::dataManager->settingsRepo->prepare_exit || exitController()->exitInProgress()) return;
    m_exitUnattended = true;
    m_exitKeepTray = isHidden();
    exit_reason = reason;
    on_menu_exit_triggered();
}

void MainWindow::toggle_system_proxy() {
    auto currentState = Configs::dataManager->settingsRepo->spmode_system_proxy;
    if (currentState) {
        connection()->setSystemProxy(false);
    } else {
        connection()->setSystemProxy(true);
    }
}

void MainWindow::toggle_tun() {
    const auto state = connection()->connectionState();
    if (state == ConnectionState::Connecting || state == ConnectionState::Stopping) return;
    connection()->setTun(!Configs::dataManager->settingsRepo->spmode_vpn);
}

bool MainWindow::StopVPNProcess() {
    supervisor()->killForPrivilegeChange();
    return true;
}

void MainWindow::show_startstop_menu() {
    if (!Configs::dataManager->settingsRepo->kill_switch) return;
    QMenu menu(this);
    connect(menu.addAction(tr("Disable kill switch")), &QAction::triggered, this, [this] { confirm_disable_kill_switch(); });
    auto *button = ui->toolButton_startstop;
    menu.exec(button->mapToGlobal(QPoint(0, button->height())));
}

void MainWindow::confirm_disable_kill_switch() {
    auto *box = new QMessageBox(QMessageBox::Warning, tr("Disable kill switch"),
                                tr("Turn off the kill switch? Traffic that does not go through Throne will no longer be blocked."),
                                QMessageBox::NoButton, this);
    box->setAttribute(Qt::WA_DeleteOnClose);
    auto *disable = box->addButton(tr("Disable kill switch"), QMessageBox::DestructiveRole);
    auto *cancel = box->addButton(QMessageBox::Cancel);
    // Cancel is the default, so a stray Enter cannot complete the two-step disable.
    box->setDefaultButton(cancel);
    box->setEscapeButton(cancel);
    connect(box, &QMessageBox::finished, this, [this, box, disable] {
        if (box->clickedButton() == disable) connection()->disableKillSwitch();
    });
    box->open();
}

namespace {

// [major, minor, patch, stage, number]; alpha, beta and rc are stages 1-3, so they rank below the release itself.
using Version = std::array<int, 5>;
constexpr int kReleaseStage = 4;

std::optional<Version> parseVersion(const QString &text) {
    static const QRegularExpression pattern(QStringLiteral(R"(^v?(\d+)\.(\d+)\.(\d+)(?:-(alpha|beta|rc)\.?(\d*))?$)"));
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch()) return std::nullopt;
    const auto stage = match.captured(4);
    const int stageRank = stage.isEmpty() ? kReleaseStage
                        : stage == QLatin1String("alpha") ? 1
                        : stage == QLatin1String("beta") ? 2 : 3;
    return Version{match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt(), stageRank,
                   match.captured(5).toInt()};
}

struct UpdateOffer {
    QString tag;
    QUrl download;
    QUrl page;
    bool prerelease = false;
    QString notes;
    QByteArray sha256;
};

bool isGitHubReleaseUrl(const QUrl &url, const QString &pathPrefix) {
    return url.isValid() && url.scheme() == "https" && url.host() == "github.com" && url.userInfo().isEmpty() &&
           url.port() == -1 && url.path().startsWith(pathPrefix, Qt::CaseInsensitive);
}

QByteArray releaseSha256(const QString &digest) {
    static const QRegularExpression pattern(QStringLiteral("^sha256:([a-fA-F0-9]{64})$"));
    return pattern.match(digest).captured(1).toLower().toLatin1();
}

// Sections after the running version up to the offered one; a stable release's own section covers its pre-releases.
QString releaseNotes(const QString &changelog, const Version &current, const Version &offered) {
    const bool withPreReleases = offered.at(3) != kReleaseStage;

    QStringList sections;
    QString heading;
    QStringList body;
    const auto flush = [&] {
        const auto version = parseVersion(heading);
        const auto text = body.join('\n').trimmed();
        if (!version || text.isEmpty() || *version <= current || *version > offered) return;
        if (version->at(3) != kReleaseStage && !withPreReleases) return;
        sections << QStringLiteral("#### ") + heading + QStringLiteral("\n\n") + text;
    };
    for (auto line : changelog.split('\n')) {
        if (line.endsWith('\r')) line.chop(1);
        if (line.startsWith(QLatin1String("#### "))) {
            flush();
            heading = line.mid(5).trimmed();
            body.clear();
        } else {
            body << line;
        }
    }
    flush();
    return sections.join(QStringLiteral("\n\n"));
}

constexpr auto dashboardDownloadURL = "https://github.com/SagerNet/sing-box-dashboard/archive/refs/heads/gh-pages.zip";

} // namespace

void MainWindow::OpenDashboard() {
    const auto &settings = *Configs::dataManager->settingsRepo;
    const auto port = settings.core_box_api_port;
    if (port <= 0) {
        MessageBoxWarning(software_name, tr("The sing-box API is disabled. Set a listen port in Settings > Integration Settings > Core APIs."));
        return;
    }
    if (Engine::Lifecycle::RunningProfileId() < 0) {
        MessageBoxWarning(software_name, tr("Start a profile first; the dashboard is served by the running core."));
        return;
    }

    const auto show = [this, port] {
        Engine::Dashboard::SeedApi();
        // Fragment, not query: browsers never send it to the server.
        QUrl url(QString("http://127.0.0.1:%1/dashboard/throne.html").arg(port));
        url.setFragment(QString("secret=%1&url=127.0.0.1:%2")
                            .arg(QString::fromUtf8(QUrl::toPercentEncoding(Configs::dataManager->settingsRepo->core_box_api_secret)))
                            .arg(port),
                        QUrl::StrictMode);
        QDesktopServices::openUrl(url);
    };

    Engine::Dashboard::SeedApi();
    if (QFile::exists(QDir(Configs::apiDashboardDir).filePath("index.html"))) {
        show();
        return;
    }

    if (QMessageBox::question(this, tr("Web dashboard"),
                              tr("The dashboard is not installed yet. Download it now?"))
        != QMessageBox::StandardButton::Yes) {
        return;
    }

    runOnNewThread([=, this] {
        if (!mu_download_dashboard.tryLock()) {
            runOnUiThread([=, this] {
                MessageBoxWarning(tr("Cannot start"), tr("A dashboard download is already running"));
            });
            return;
        }
        const auto archive = QString("throne-dashboard.zip");
        auto error = NetworkRequestHelper::DownloadAsset(dashboardDownloadURL, archive, true);
        if (error.isEmpty()) {
            bool ok = false;
            error = API::defaultClient->InstallDashboard(&ok, Configs::GetBasePath() + "/" + archive,
                                                         QDir(Configs::apiDashboardDir).absolutePath());
            if (!ok && error.isEmpty()) error = tr("The core did not answer.");
        }
        QFile::remove(Configs::GetBasePath() + "/" + archive);
        mu_download_dashboard.unlock();

        runOnUiThread([=, this] {
            if (!error.isEmpty()) {
                MessageBoxWarning(tr("Failed to install the dashboard"), error);
                return;
            }
            show();
        });
    });
}

void MainWindow::CheckUpdate(bool fork) {
    if (m_updateInProgress) return;
    const auto title = fork ? tr("4Throne+ updates") : tr("Official Throne releases");
    const auto repo = fork ? QStringLiteral(NKR_THRONE_FORK_REPOSITORY) : QStringLiteral("throneproj/Throne");
    if (repo.isEmpty()) {
        MessageBoxInfo(title, tr("This build has no GitHub repository configured for 4Throne+ releases."));
        return;
    }

    QString platform;
#ifdef Q_OS_WIN
#  ifdef Q_PROCESSOR_ARM_64
    platform = "windows-arm64";
#  elif defined(Q_OS_WIN64)
    platform = WinVersion::IsBuildNumGreaterOrEqual(BuildNumber::Windows_10_1809) ? "windows64" : "windowslegacy64";
#  else
    platform = "windows32";
#  endif
#elif defined(Q_OS_LINUX)
#  ifdef Q_PROCESSOR_X86_64
    platform = "linux-amd64";
#  elif defined(Q_PROCESSOR_ARM_64)
    platform = "linux-arm64";
#  endif
#elif defined(Q_OS_MACOS)
#  ifdef Q_PROCESSOR_X86_64
    platform = "macos-amd64";
#  elif defined(Q_PROCESSOR_ARM_64)
    platform = "macos-arm64";
#  endif
#endif
    if (platform.isEmpty()) {
        MessageBoxInfo(title, tr("There is no release archive for this platform."));
        return;
    }

    const auto setBusy = [this](bool busy) {
        m_updateInProgress = busy;
        ui->actionCheck_For_Update->setEnabled(!busy);
        ui->actionCheck_Fork_Update->setEnabled(!busy);
    };
    setBusy(true);
    const bool allowBeta = Configs::dataManager->settingsRepo->allow_beta_update;
    const auto current = parseVersion(fork ? QStringLiteral(NKR_VERSION) : QStringLiteral(NKR_THRONE_UPSTREAM_VERSION));
    runOnNewThread([=, this] {
        HttpGetOptions options;
        options.strictTls = true;
        options.maxBytes = 8 * 1024 * 1024;
        const auto api = QStringLiteral("https://api.github.com/repos/") + repo;
        const auto response = NetworkRequestHelper::HttpGet(api + "/releases", options);
        const auto releases = QJsonDocument::fromJson(response.data);
        if (!response.error.isEmpty() || !releases.isArray()) {
            const auto error = response.error.isEmpty() ? tr("GitHub returned an invalid release list.") : response.error;
            runOnUiThread([=] {
                setBusy(false);
                MessageBoxWarning(title, error);
            });
            return;
        }

        UpdateOffer offer;
        std::optional<Version> best;
        const auto assetSuffix = '-' + platform + ".zip";
        const auto releasePrefix = '/' + repo + "/releases/";
        for (const auto &entry : releases.array()) {
            const auto release = entry.toObject();
            const auto tag = release["tag_name"].toString();
            const auto parsed = parseVersion(tag);
            const bool prerelease = release["prerelease"].toBool();
            if (release["draft"].toBool() || (prerelease && !allowBeta) || !parsed || !current ||
                *parsed < *current || (fork && *parsed == *current) || (best && *parsed <= *best)) continue;

            for (const auto &assetEntry : release["assets"].toArray()) {
                const auto asset = assetEntry.toObject();
                if (!asset["name"].toString().endsWith(assetSuffix)) continue;
                const QUrl download(asset["browser_download_url"].toString());
                const QUrl page(release["html_url"].toString());
                if (!isGitHubReleaseUrl(download, releasePrefix + "download/") ||
                    !isGitHubReleaseUrl(page, releasePrefix + "tag/")) continue;
                best = parsed;
                offer = {tag, download, page, prerelease, release["body"].toString(),
                         releaseSha256(asset["digest"].toString())};
                break;
            }
        }

        if (!best) {
            runOnUiThread([=] {
                setBusy(false);
                MessageBoxInfo(title, fork ? tr("No newer 4Throne+ release is available for this platform.")
                                           : tr("No compatible official Throne release is available for this platform."));
            });
            return;
        }

        if (!fork && *best > *current) {
            options.headers = {{"Accept", "application/vnd.github.raw+json"}};
            const auto changelog = NetworkRequestHelper::HttpGet(
                api + "/contents/CHANGELOG.md?ref=" + QString::fromLatin1(QUrl::toPercentEncoding(offer.tag)), options);
            if (changelog.error.isEmpty()) {
                const auto notes = releaseNotes(QString::fromUtf8(changelog.data), *current, *best);
                if (!notes.isEmpty()) offer.notes = notes;
            }
        }

        runOnUiThread([=, this] {
            const auto headless = Sys::HostPresence::OtherHeadless();
            const bool headlessSameInstall = headless && Sys::HostPresence::SameInstall(*headless, QCoreApplication::applicationDirPath());
            bool allowUpdater = !Configs::dataManager->settingsRepo->flag_use_appdata;
            const QDir applicationDir(QCoreApplication::applicationDirPath());
#ifdef Q_OS_WIN
            if (!Sys::CoreElevation::InstallDirWritable() && Sys::CoreElevation::CanGrant()) allowUpdater = true;
            const bool hasUpdater = applicationDir.exists("updater.exe");
#else
            const bool hasUpdater = applicationDir.exists("updater");
#endif

            QStringList notices;
            if (headlessSameInstall) {
                notices << tr("Stop the background Throne process (PID %1) before installing an update.").arg(headless->pid);
            } else if (!allowUpdater || !hasUpdater) {
                notices << tr("Use the release page to install an update for this installation.");
            }
            if (fork && offer.sha256.isEmpty()) {
                notices << tr("This archive has no SHA-256 checksum. The in-app installer needs it to verify the download.");
            }
            if (!fork) notices << tr("Installing this release will replace 4Throne+ with official Throne.");

            const bool canInstall = allowUpdater && hasUpdater && !headlessSameInstall && (!fork || !offer.sha256.isEmpty());
            const auto product = fork ? QStringLiteral("4Throne+") : QStringLiteral("Throne");
            auto *dialog = new DialogUpdate(product + ' ' + offer.tag, fork, offer.prerelease, offer.notes, offer.page,
                                            canInstall, notices.join('\n'), this);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            connect(dialog, &QDialog::finished, this, [=](int result) {
                if (result != QDialog::Accepted) setBusy(false);
            });
            connect(dialog, &DialogUpdate::updateRequested, this, [=, this] {
                runOnNewThread([=, this] {
                    const auto error = NetworkRequestHelper::DownloadAsset(offer.download.toString(QUrl::FullyEncoded),
                                                                           "Throne.zip", false, true, offer.sha256);
                    runOnUiThread([=, this] {
                        if (!error.isEmpty()) {
                            setBusy(false);
                            MessageBoxWarning(tr("Failed to download update assets"), error);
                            return;
                        }
                        const auto question = fork ? tr("The update is ready. Restart to install it?")
                                                   : tr("Official Throne is ready. Restart to replace this 4Throne+ installation?");
                        const auto answer = QMessageBox::question(this, title, question, QMessageBox::Yes | QMessageBox::No,
                                                                  fork ? QMessageBox::Yes : QMessageBox::No);
                        setBusy(false);
                        if (answer == QMessageBox::Yes) {
                            exit_reason = ExitReason::RunUpdater;
                            on_menu_exit_triggered();
                        } else {
                            QFile::remove(QDir(Configs::GetBasePath()).filePath("Throne.zip"));
                        }
                    });
                });
            });
            dialog->open();
        });
    });
}
