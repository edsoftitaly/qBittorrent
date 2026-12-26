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

#pragma once

#include <QObject>

#include "base/path.h"
#include "base/selfupdate.h"

namespace Net
{
    struct DownloadResult;
}

// Looks for a new release, downloads its installer in the background and runs it unattended.
// Exactly one of `noUpdateAvailable()`, `updateReady()` and `failed()` is emitted after `start()`.
class SelfUpdater final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SelfUpdater)

public:
    using QObject::QObject;

    void start();
    const SelfUpdate::Release &release() const;

    // Starts the installer. It waits for this process to exit, so the caller must quit
    // the application when this function returns `true`.
    bool launchInstaller();

signals:
    void downloadStarted();
    void noUpdateAvailable();
    void updateReady();
    void failed(const QString &reason);

private:
    void handleReleaseInfo(const Net::DownloadResult &result);
    void handleInstaller(const Net::DownloadResult &result);
    void fail(const QString &reason);
    bool isInstallerValid() const;

    SelfUpdate::Release m_release;
    Path m_installerPath;
};
