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

#include <QtTypes>
#include <QByteArray>
#include <QString>

#include "base/3rdparty/expected.hpp"
#include "base/utils/version.h"

// Platform independent part of the self-updater: interprets the metadata of a GitHub release
// and verifies the installer that belongs to it.
namespace SelfUpdate
{
    using Version = Utils::Version<4, 3>;

    inline const qint64 MAX_INSTALLER_SIZE = 300 * 1024 * 1024;

    struct Release
    {
        Version version;
        QString pageURL;
        QString installerName;
        QString installerURL;
        qint64 installerSize = 0;
        QByteArray installerSHA256;  // lower case hex
    };

    // "owner/name" of the GitHub repository that provides the releases
    QString repository();
    QString latestReleaseURL();

    // `arch` is the architecture suffix used in installer file names, e.g. "x64"
    nonstd::expected<Release, QString> parseRelease(const QByteArray &data, const QString &repository, const QString &arch);
    bool isNewer(const Version &remote, const Version &current, bool isCurrentPrerelease);
    bool verifyInstaller(const QByteArray &data, const Release &release);
}
