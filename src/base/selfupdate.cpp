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

#include "selfupdate.h"

#include <algorithm>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include "base/global.h"

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("SelfUpdate", text);
    }

    bool isSHA256Hex(const QString &str)
    {
        return (str.size() == 64) && std::ranges::all_of(str, [](const QChar c)
        {
            return ((c >= u'0') && (c <= u'9')) || ((c >= u'a') && (c <= u'f'));
        });
    }
}

QString SelfUpdate::repository()
{
    return QStringLiteral(QBT_SELF_UPDATE_REPOSITORY);
}

QString SelfUpdate::latestReleaseURL()
{
    return u"https://api.github.com/repos/%1/releases/latest"_s.arg(repository());
}

nonstd::expected<SelfUpdate::Release, QString> SelfUpdate::parseRelease(const QByteArray &data, const QString &repository, const QString &arch)
{
    const QJsonDocument json = QJsonDocument::fromJson(data);
    if (!json.isObject())
        return nonstd::make_unexpected(tr("Release info is not valid JSON"));

    const QJsonObject root = json.object();
    if (root[u"draft"_s].toBool() || root[u"prerelease"_s].toBool())
        return nonstd::make_unexpected(tr("Latest release is not a stable one"));

    QString versionString = root[u"tag_name"_s].toString();
    if (versionString.startsWith(u'v'))
        versionString.remove(0, 1);

    Release release;
    release.version = Version(versionString);
    if (!release.version.isValid())
        return nonstd::make_unexpected(tr("Release has an invalid version: \"%1\"").arg(versionString));

    release.pageURL = u"https://github.com/%1/releases/latest"_s.arg(repository);
    release.installerName = u"qbittorrent_%1_%2_setup.exe"_s.arg(versionString, arch);

    const QJsonArray assets = root[u"assets"_s].toArray();
    for (const QJsonValue &value : assets)
    {
        const QJsonObject asset = value.toObject();
        if (asset[u"name"_s].toString() != release.installerName)
            continue;

        release.installerURL = asset[u"browser_download_url"_s].toString();
        if (!release.installerURL.startsWith(u"https://github.com/%1/releases/download/"_s.arg(repository), Qt::CaseInsensitive))
            return nonstd::make_unexpected(tr("Installer is hosted in an unexpected location: \"%1\"").arg(release.installerURL));

        release.installerSize = asset[u"size"_s].toInteger();
        if ((release.installerSize <= 0) || (release.installerSize > MAX_INSTALLER_SIZE))
            return nonstd::make_unexpected(tr("Installer has an unexpected size"));

        const QString digestPrefix = u"sha256:"_s;
        const QString digest = asset[u"digest"_s].toString().toLower();
        const QString hash = digest.mid(digestPrefix.size());
        if (!digest.startsWith(digestPrefix) || !isSHA256Hex(hash))
            return nonstd::make_unexpected(tr("Installer has no SHA-256 checksum"));
        release.installerSHA256 = hash.toLatin1();

        return release;
    }

    return nonstd::make_unexpected(tr("Release has no installer named \"%1\"").arg(release.installerName));
}

bool SelfUpdate::isNewer(const Version &remote, const Version &current, const bool isCurrentPrerelease)
{
    if (!remote.isValid())
        return false;
    return (remote > current) || (isCurrentPrerelease && (remote == current));
}

bool SelfUpdate::verifyInstaller(const QByteArray &data, const Release &release)
{
    return (data.size() == release.installerSize)
        && (QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() == release.installerSHA256);
}
