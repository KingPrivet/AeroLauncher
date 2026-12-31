// SPDX-FileCopyrightText: 2023 Rachel Powers <508861+Ryex@users.noreply.github.com>
//
// SPDX-License-Identifier: GPL-3.0-only

/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2023 Rachel Powers <508861+Ryex@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 */

#include "PrismExternalUpdater.h"

#include <QCoreApplication>
#include <QDir>
#include <QMessageBox>
#include <QProcess>
#include <QPointer>
#include <QDateTime>
#include <QProgressDialog>
#include <QSettings>
#include <QTimer>
#include <algorithm>
#include <memory>

#include "StringUtils.h"

#include "BuildConfig.h"

#include "ui/dialogs/UpdateAvailableDialog.h"

class PrismExternalUpdater::Private {
   public:
    QDir appDir;
    QDir dataDir;
    QTimer updateTimer;
    bool allowBeta{};
    bool autoCheck{};
    double updateInterval{};
    QDateTime lastCheck;
    std::unique_ptr<QSettings> settings;

    QPointer<QWidget> parent;
    QPointer<QProcess> checkProcess;
    QPointer<QProgressDialog> progress;
    QPointer<UpdateAvailableDialog> offer;
    bool manualCheck = false;
    bool timedOut = false;
};

PrismExternalUpdater::PrismExternalUpdater(QWidget* parent, const QString& appDir, const QString& dataDir)
    : priv(new PrismExternalUpdater::Private())
{
    priv->appDir = QDir(appDir);
    priv->dataDir = QDir(dataDir);
    auto settingsFile = priv->dataDir.absoluteFilePath("prismlauncher_update.cfg");
    priv->settings = std::make_unique<QSettings>(settingsFile, QSettings::Format::IniFormat);
    priv->allowBeta = priv->settings->value("allow_beta", false).toBool();
    priv->autoCheck = priv->settings->value("auto_check", true).toBool();
    bool intervalOk = false;
    // default once per day
    priv->updateInterval = priv->settings->value("update_interval", 86400).toInt(&intervalOk);
    if (!intervalOk) {
        priv->updateInterval = 86400;
    }
    if (const auto lastCheck = priv->settings->value("last_check"); !lastCheck.isNull() && lastCheck.isValid()) {
        priv->lastCheck = QDateTime::fromString(lastCheck.toString(), Qt::ISODate);
    }
    priv->parent = parent;
    priv->updateTimer.setSingleShot(true);
    connectTimer();
    resetAutoCheckTimer();
    if (priv->autoCheck && priv->updateInterval == 0) {  // "On Launch"
        checkForUpdates(false);
    }
}

PrismExternalUpdater::~PrismExternalUpdater()
{
    if (priv->updateTimer.isActive()) {
        priv->updateTimer.stop();
    }
    disconnectTimer();
    if (priv->checkProcess) {
        disconnect(priv->checkProcess, nullptr, this, nullptr);
        priv->checkProcess->kill();
    }
    if (priv->progress)
        delete priv->progress;
    if (priv->offer)
        delete priv->offer;
    priv->settings->sync();
    delete priv;
}

void PrismExternalUpdater::checkForUpdates()
{
    checkForUpdates(true);
}

void PrismExternalUpdater::checkForUpdates(bool triggeredByUser)
{
    if (!triggeredByUser && !priv->autoCheck)
        return;

    if (priv->offer) {
        if (triggeredByUser) {
            priv->offer->raise();
            priv->offer->activateWindow();
        }
        return;
    }

    auto showProgress = [this]() {
        if (!priv->progress) {
            auto* dialog = new QProgressDialog(tr("Checking for updates..."), "", 0, 0, priv->parent);
            dialog->setMinimumDuration(0);
            dialog->setCancelButton(nullptr);
            dialog->setAttribute(Qt::WA_DeleteOnClose);
            dialog->setWindowModality(Qt::WindowModal);
            priv->progress = dialog;
        }
        priv->progress->show();
    };
    if (priv->checkProcess) {
        if (triggeredByUser) {
            priv->manualCheck = true;
            showProgress();
        }
        return;
    }

    auto* proc = new QProcess(this);
    priv->checkProcess = proc;
    priv->manualCheck = triggeredByUser;
    priv->timedOut = false;
    priv->updateTimer.stop();
    if (triggeredByUser)
        showProgress();

    auto exeName = QStringLiteral("%1_updater").arg(BuildConfig.LAUNCHER_APP_BINARY_NAME);
#ifdef Q_OS_WIN32
    exeName.append(".exe");
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("__COMPAT_LAYER", "RUNASINVOKER");
    proc->setProcessEnvironment(env);
#else
    exeName = QString("bin/%1").arg(exeName);
#endif
    QStringList args = { "--check-only", "--dir", priv->dataDir.absolutePath(), "--debug" };
    if (priv->allowBeta)
        args.append("--pre-release");

    auto finish = [this, proc](bool failed, int exitCode) {
        if (priv->checkProcess != proc)
            return;
        const bool manual = priv->manualCheck;
        const bool notify = manual || priv->autoCheck;
        const auto output = QString::fromUtf8(proc->readAllStandardOutput());
        const auto error = QString::fromUtf8(proc->readAllStandardError());
        const auto reason = priv->timedOut ? tr("The update check timed out.") : proc->errorString();
        priv->checkProcess = nullptr;
        proc->deleteLater();
        if (priv->progress) {
            priv->progress->close();
            priv->progress = nullptr;
        }
        priv->lastCheck = QDateTime::currentDateTime();
        priv->settings->setValue("last_check", priv->lastCheck.toString(Qt::ISODate));
        priv->settings->sync();
        resetAutoCheckTimer();

        auto message = [this](QMessageBox::Icon icon, const QString& title, const QString& body, const QString& detail = {}) {
            auto* box = new QMessageBox(icon, title, body, QMessageBox::Ok, priv->parent);
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->setDetailedText(detail);
            box->setMinimumWidth(460);
            box->open();
        };
        if (failed || exitCode == 1) {
            qWarning() << "Update check failed" << reason << error;
            if (manual)
                message(QMessageBox::Warning, tr("Update Check Error"), tr("There was an error running the update check."), reason + "\n" + error);
        } else if (exitCode == 100 && notify) {
            auto [firstLine, remainder1] = StringUtils::splitFirst(output, '\n');
            auto [secondLine, remainder2] = StringUtils::splitFirst(remainder1, '\n');
            auto [thirdLine, releaseNotes] = StringUtils::splitFirst(remainder2, '\n');
            Q_UNUSED(thirdLine);
            const auto versionName = StringUtils::splitFirst(firstLine, ": ").second.trimmed();
            const auto versionTag = StringUtils::splitFirst(secondLine, ": ").second.trimmed();
            if (!versionTag.isEmpty() && !versionName.isEmpty())
                offerUpdate(versionName, versionTag, releaseNotes, manual);
            else if (manual)
                message(QMessageBox::Warning, tr("Update Check Error"), tr("The updater returned an invalid release."));
        } else if (exitCode == 0 && manual) {
            message(QMessageBox::Information, tr("No Update Available"), tr("You are running the latest version."));
        } else if (exitCode != 0 && exitCode != 100 && manual) {
            message(QMessageBox::Warning, tr("Unknown Update Error"), tr("The updater exited with an unknown condition."), error);
        }
    };
    connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [finish](int code, QProcess::ExitStatus status) { finish(status != QProcess::NormalExit, code); });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(true, -1);
    });
    QTimer::singleShot(65000, this, [this, process = QPointer<QProcess>(proc)]() {
        if (process && priv->checkProcess == process) {
            priv->timedOut = true;
            process->kill();
        }
    });
    proc->start(priv->appDir.absoluteFilePath(exeName), args);
}

bool PrismExternalUpdater::getAutomaticallyChecksForUpdates()
{
    return priv->autoCheck;
}

double PrismExternalUpdater::getUpdateCheckInterval()
{
    return priv->updateInterval;
}

bool PrismExternalUpdater::getBetaAllowed()
{
    return priv->allowBeta;
}

void PrismExternalUpdater::setAutomaticallyChecksForUpdates(bool check)
{
    priv->autoCheck = check;
    priv->settings->setValue("auto_check", check);
    priv->settings->sync();
    resetAutoCheckTimer();
}

void PrismExternalUpdater::setUpdateCheckInterval(double seconds)
{
    priv->updateInterval = seconds;
    priv->settings->setValue("update_interval", seconds);
    priv->settings->sync();
    resetAutoCheckTimer();
}

void PrismExternalUpdater::setBetaAllowed(bool allowed)
{
    priv->allowBeta = allowed;
    priv->settings->setValue("allow_beta", allowed);
    priv->settings->sync();
}

void PrismExternalUpdater::resetAutoCheckTimer()
{
    if (priv->autoCheck && priv->updateInterval > 0 && !priv->checkProcess && !priv->offer) {
        auto now = QDateTime::currentDateTime();

        qint64 timeoutMs = 0;

        if (priv->lastCheck.isValid()) {
            const qint64 diff = priv->lastCheck.secsTo(now);
            const qint64 secsLeft = std::max<qint64>(priv->updateInterval - diff, 0);
            timeoutMs = secsLeft * 1000;
        }

        timeoutMs = std::min(timeoutMs, static_cast<qint64>(INT_MAX));

        qDebug() << "Auto update timer starting," << timeoutMs / 1000 << "seconds left";
        priv->updateTimer.start(static_cast<int>(timeoutMs));
    } else {
        if (priv->updateTimer.isActive()) {
            priv->updateTimer.stop();
        }
    }
}

void PrismExternalUpdater::connectTimer()
{
    connect(&priv->updateTimer, &QTimer::timeout, this, &PrismExternalUpdater::autoCheckTimerFired);
}

void PrismExternalUpdater::disconnectTimer()
{
    disconnect(&priv->updateTimer, &QTimer::timeout, this, &PrismExternalUpdater::autoCheckTimerFired);
}

void PrismExternalUpdater::autoCheckTimerFired()
{
    qDebug() << "Auto update Timer fired";
    checkForUpdates(false);
}

void PrismExternalUpdater::offerUpdate(const QString& versionName,
                                       const QString& versionTag,
                                       const QString& releaseNotes,
                                       const bool triggeredByUser)
{
    priv->settings->beginGroup("skip");
    auto shouldSkip = !triggeredByUser && priv->settings->value(versionTag, false).toBool();
    priv->settings->endGroup();

    if (shouldSkip || priv->offer)
        return;

    auto* dlg = new UpdateAvailableDialog(BuildConfig.printableVersionString(), versionName, releaseNotes, priv->parent);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    priv->offer = dlg;
    priv->updateTimer.stop();
    connect(dlg, &QDialog::finished, this, [this, versionTag](int result) {
        priv->offer = nullptr;
        priv->settings->beginGroup("skip");
        if (result == UpdateAvailableDialog::Skip)
            priv->settings->setValue(versionTag, true);
        else
            priv->settings->remove(versionTag);
        priv->settings->endGroup();
        priv->settings->sync();
        resetAutoCheckTimer();
        if (result == UpdateAvailableDialog::Install)
            performUpdate(versionTag);
    });
    dlg->open();
}

void PrismExternalUpdater::performUpdate(const QString& versionTag)
{
    QProcess proc;
    auto exeName = QStringLiteral("%1_updater").arg(BuildConfig.LAUNCHER_APP_BINARY_NAME);
#ifdef Q_OS_WIN32
    exeName.append(".exe");

    auto env = QProcessEnvironment::systemEnvironment();
    env.insert("__COMPAT_LAYER", "RUNASINVOKER");
    proc.setProcessEnvironment(env);
#else
    exeName = QString("bin/%1").arg(exeName);
#endif

    QStringList args = { "--dir", priv->dataDir.absolutePath(), "--install-version", versionTag };
    if (priv->allowBeta) {
        args.append("--pre-release");
    }

    proc.setProgram(priv->appDir.absoluteFilePath(exeName));
    proc.setArguments(args);
    auto result = proc.startDetached();
    if (!result) {
        qDebug() << "Failed to start updater:" << proc.error() << proc.errorString();
        auto* box = new QMessageBox(QMessageBox::Warning, tr("Update Check Error"), proc.errorString(), QMessageBox::Ok, priv->parent);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
        return;
    }
    QCoreApplication::exit();
}
