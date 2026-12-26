/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Edoardo Napoli
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "selfupdater.h"

#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QSysInfo>

#include "base/global.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"
#include "base/version.h"

namespace
{
    Path updatesFolder()
    {
        return specialFolderLocation(SpecialFolder::Cache) / Path(u"updates"_s);
    }

    Path installFolder()
    {
        return Path(QCoreApplication::applicationDirPath());
    }

    QString installerArch()
    {
        const QString arch = QSysInfo::buildCpuArchitecture();
        return (arch == u"x86_64") ? u"x64"_s : arch;
    }
}

void SelfUpdater::start()
{
    // Portable copies and development builds weren't put in place by the installer
    if (!(installFolder() / Path(u"uninst.exe"_s)).exists())
    {
        fail(tr("This copy of qBittorrent wasn't set up by the installer, so it can't update itself."));
        return;
    }

    // Never run something that was fetched over a connection nobody authenticated
    if (Preferences::instance()->isIgnoreSSLErrors())
    {
        fail(tr("Updates are disabled while \"Ignore SSL errors\" is enabled."));
        return;
    }

    Net::DownloadManager::instance()->download(Net::DownloadRequest(SelfUpdate::latestReleaseURL()).limit(5 * 1024 * 1024)
        , Preferences::instance()->useProxyForGeneralPurposes(), this, &SelfUpdater::handleReleaseInfo);
}

const SelfUpdate::Release &SelfUpdater::release() const
{
    return m_release;
}

void SelfUpdater::handleReleaseInfo(const Net::DownloadResult &result)
{
    if (result.status != Net::DownloadStatus::Success)
    {
        fail(tr("Failed to download the release info. URL: \"%1\". Error: \"%2\"").arg(result.url, result.errorString));
        return;
    }

    const auto release = SelfUpdate::parseRelease(result.data, SelfUpdate::repository(), installerArch());
    if (!release)
    {
        fail(release.error());
        return;
    }

    const SelfUpdate::Version currentVersion {QBT_VERSION_MAJOR, QBT_VERSION_MINOR, QBT_VERSION_BUGFIX, QBT_VERSION_BUILD};
    const bool isPrerelease = !QStringLiteral(QBT_VERSION_STATUS).isEmpty();
    if (!SelfUpdate::isNewer(release->version, currentVersion, isPrerelease))
    {
        // Leftovers of the previous update
        if (updatesFolder().exists())
            Utils::Fs::removeDirRecursively(updatesFolder());
        emit noUpdateAvailable();
        return;
    }

    m_release = *release;
    m_installerPath = updatesFolder() / Path(m_release.installerName);

    // The user may have postponed the installation
    if (isInstallerValid())
    {
        emit updateReady();
        return;
    }

    LogMsg(tr("Downloading qBittorrent update. Version: \"%1\"").arg(m_release.version.toString()));
    emit downloadStarted();
    Net::DownloadManager::instance()->download(
        Net::DownloadRequest(m_release.installerURL).limit(m_release.installerSize).allowInsecureRedirect(false)
        , Preferences::instance()->useProxyForGeneralPurposes(), this, &SelfUpdater::handleInstaller);
}

void SelfUpdater::handleInstaller(const Net::DownloadResult &result)
{
    if (result.status != Net::DownloadStatus::Success)
    {
        fail(tr("Failed to download the update. URL: \"%1\". Error: \"%2\"").arg(result.url, result.errorString));
        return;
    }

    if (!SelfUpdate::verifyInstaller(result.data, m_release))
    {
        fail(tr("The downloaded update is corrupted. URL: \"%1\"").arg(result.url));
        return;
    }

    if (!Utils::Fs::mkpath(updatesFolder()))
    {
        fail(tr("Failed to create the folder \"%1\"").arg(updatesFolder().toString()));
        return;
    }
    if (const auto saveResult = Utils::IO::saveToFile(m_installerPath, result.data); !saveResult)
    {
        fail(tr("Failed to save the update. File: \"%1\". Error: \"%2\"").arg(m_installerPath.toString(), saveResult.error()));
        return;
    }

    LogMsg(tr("qBittorrent update is ready to be installed. Version: \"%1\"").arg(m_release.version.toString()));
    emit updateReady();
}

bool SelfUpdater::isInstallerValid() const
{
    if (!m_installerPath.exists())
        return false;

    const auto data = Utils::IO::readFile(m_installerPath, SelfUpdate::MAX_INSTALLER_SIZE);
    return data && SelfUpdate::verifyInstaller(*data, m_release);
}

bool SelfUpdater::launchInstaller()
{
    // The file might have been sitting on the disk for a while
    if (!isInstallerValid())
    {
        LogMsg(tr("The downloaded update is corrupted. File: \"%1\"").arg(m_installerPath.toString()), Log::WARNING);
        return false;
    }

    // The options are handled in `dist/windows/autoupdate.nsh`
    const QString arguments = uR"(/S /AUTOUPDATE /WAITPID=%1 /TARGETDIR="%2")"_s
        .arg(QString::number(QCoreApplication::applicationPid()), QDir::toNativeSeparators(installFolder().data()));

    QProcess process;
    process.setProgram(m_installerPath.data());
#ifdef Q_OS_WIN
    process.setNativeArguments(arguments);
#endif
    process.setWorkingDirectory(updatesFolder().data());
    if (!process.startDetached())
    {
        LogMsg(tr("Failed to start the update installer. File: \"%1\". Error: \"%2\"")
            .arg(m_installerPath.toString(), process.errorString()), Log::WARNING);
        return false;
    }

    return true;
}

void SelfUpdater::fail(const QString &reason)
{
    LogMsg(tr("Program update failed. Reason: %1").arg(reason), Log::WARNING);
    emit failed(reason);
}
