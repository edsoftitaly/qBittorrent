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

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QTest>

#include "base/global.h"
#include "base/selfupdate.h"

using SelfUpdate::Version;

namespace
{
    const QString REPO = u"owner/qBittorrent"_s;
    const QByteArray INSTALLER = QByteArrayLiteral("installer content");

    QJsonObject makeAsset(const QString &name = u"qbittorrent_5.3.2_x64_setup.exe"_s)
    {
        return {
            {u"name"_s, name},
            {u"size"_s, INSTALLER.size()},
            {u"digest"_s, QString(u"sha256:"_s + QString::fromLatin1(QCryptographicHash::hash(INSTALLER, QCryptographicHash::Sha256).toHex()))},
            {u"browser_download_url"_s, QString(u"https://github.com/owner/qBittorrent/releases/download/v5.3.2/"_s + name)}
        };
    }

    QByteArray makeRelease(const QJsonObject &asset, const QString &tag = u"v5.3.2"_s, const bool prerelease = false)
    {
        const QJsonObject other = makeAsset(u"source.zip"_s);
        return QJsonDocument(QJsonObject {
            {u"tag_name"_s, tag},
            {u"draft"_s, false},
            {u"prerelease"_s, prerelease},
            {u"assets"_s, QJsonArray {other, asset}}
        }).toJson();
    }
}

class TestSelfUpdate final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TestSelfUpdate)

public:
    TestSelfUpdate() = default;

private slots:
    void testValidRelease() const
    {
        const auto release = SelfUpdate::parseRelease(makeRelease(makeAsset()), REPO, u"x64"_s);
        QVERIFY(release);
        QVERIFY(release->version == Version(5, 3, 2));
        QCOMPARE(release->installerName, u"qbittorrent_5.3.2_x64_setup.exe"_s);
        QVERIFY(SelfUpdate::verifyInstaller(INSTALLER, *release));
        QVERIFY(!SelfUpdate::verifyInstaller(QByteArray(INSTALLER + 'x'), *release));
        QVERIFY(!SelfUpdate::verifyInstaller(QByteArray(INSTALLER.size(), 'x'), *release));
        QVERIFY(!SelfUpdate::verifyInstaller({}, *release));
    }

    void testFourComponentsVersion() const
    {
        QJsonObject asset = makeAsset(u"qbittorrent_5.3.2.1_x64_setup.exe"_s);
        const auto release = SelfUpdate::parseRelease(makeRelease(asset, u"v5.3.2.1"_s), REPO, u"x64"_s);
        QVERIFY(release);
        QVERIFY(release->version == Version(5, 3, 2, 1));
    }

    void testRejectedReleases() const
    {
        const auto isRejected = [](const QByteArray &data, const QString &arch = u"x64"_s)
        {
            return !SelfUpdate::parseRelease(data, REPO, arch);
        };

        QVERIFY(isRejected({}));
        QVERIFY(isRejected("<html></html>"));
        QVERIFY(isRejected(R"({"message": "Not Found"})"));
        QVERIFY(isRejected(makeRelease(makeAsset(), u"nightly"_s)));
        QVERIFY(isRejected(makeRelease(makeAsset(), u"v5.3.2"_s, true)));
        QVERIFY(isRejected(makeRelease(makeAsset(), u"v5.3.3"_s)));  // installer of another version
        QVERIFY(isRejected(makeRelease(makeAsset()), u"arm64"_s));

        QJsonObject asset = makeAsset();
        asset[u"digest"_s] = QJsonValue::Null;
        QVERIFY(isRejected(makeRelease(asset)));
        asset[u"digest"_s] = u"sha256:1234"_s;
        QVERIFY(isRejected(makeRelease(asset)));

        for (const QString &url : {u"http://github.com/owner/qBittorrent/releases/download/v5.3.2/a.exe"_s
            , u"https://example.com/owner/qBittorrent/releases/download/v5.3.2/a.exe"_s
            , u"https://github.com/other/qBittorrent/releases/download/v5.3.2/a.exe"_s})
        {
            asset = makeAsset();
            asset[u"browser_download_url"_s] = url;
            QVERIFY(isRejected(makeRelease(asset)));
        }

        for (const qint64 size : {qint64 {0}, qint64 {-1}, (SelfUpdate::MAX_INSTALLER_SIZE + 1)})
        {
            asset = makeAsset();
            asset[u"size"_s] = size;
            QVERIFY(isRejected(makeRelease(asset)));
        }
    }

    void testIsNewer() const
    {
        const Version current {5, 3, 2};
        QVERIFY(SelfUpdate::isNewer({5, 3, 3}, current, false));
        QVERIFY(SelfUpdate::isNewer({5, 3, 2, 1}, current, false));
        QVERIFY(SelfUpdate::isNewer({5, 10, 0}, current, false));
        QVERIFY(!SelfUpdate::isNewer(current, current, false));
        QVERIFY(SelfUpdate::isNewer(current, current, true));
        QVERIFY(!SelfUpdate::isNewer({5, 3, 1}, current, true));
        QVERIFY(!SelfUpdate::isNewer({}, current, true));
    }
};

QTEST_APPLESS_MAIN(TestSelfUpdate)
#include "testselfupdate.moc"
