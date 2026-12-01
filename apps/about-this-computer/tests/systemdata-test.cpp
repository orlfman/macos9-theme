#include "systemdata.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <thread>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace About;

namespace
{
struct Fixture {
    QTemporaryDir dir;
    SystemPaths paths;

    Fixture()
        : paths{dir.path(), {dir.filePath(u"user-data"_s), dir.filePath(u"usr/share"_s)}, {u"KDE"_s}, getuid(), {}}
    {
    }

    void file(const QString &path, const QByteArray &bytes)
    {
        QFile output(dir.filePath(path));
        QVERIFY(QDir().mkpath(QFileInfo(output).absolutePath()));
        QVERIFY(output.open(QIODevice::WriteOnly));
        QCOMPARE(output.write(bytes), bytes.size());
    }

    void desktop(const QString &id, const QByteArray &name, const QByteArray &extra = {},
                 const QString &dataDir = u"usr/share"_s)
    {
        file(dataDir + u"/applications/"_s + id + u".desktop"_s,
             "[Desktop Entry]\nType=Application\nName=" + name + "\nIcon=test-app\n" + extra);
    }

    void pss(int pid, int kib)
    {
        file(u"proc/%1/smaps_rollup"_s.arg(pid),
             "Rss: 100000 kB\nPss: " + QByteArray::number(kib) + " kB\nPss_File: 90 kB\n");
    }

    void cgroup(const QString &unit, const QByteArray &pids)
    {
        file(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/%2/cgroup.procs"_s
                 .arg(paths.uid).arg(unit), pids);
    }

    void proc(int pid, int ppid, const QString &exe, const QByteArray &name = "test")
    {
        const auto root = u"proc/%1/"_s.arg(pid);
        file(root + u"stat"_s, QByteArray::number(pid) + " (" + name + ") S " + QByteArray::number(ppid) + " 0 0\n");
        QVERIFY(QFile::link(exe, dir.filePath(root + u"exe"_s)));
    }
};

const QByteArray SwapHeader = "Filename\tType\tSize\tUsed\tPriority\n";
}

class SystemDataTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void distro_data();
    void distro();
    void swaps_data();
    void swaps();
    void systemdApps();
    void processFallback();
    void systemdAppInventory();
    void launcherPrefixes_data();
    void launcherPrefixes();
    void splitApplication();
    void sharedExecutableAttribution();
    void excludesDbusSubtree_data();
    void excludesDbusSubtree();
    void zombieAndCache();
    void directoryCacheAndParser();
    void launcherMetadataChanges_data();
    void launcherMetadataChanges();
    void desktopLinkTargets_data();
    void desktopLinkTargets();
    void cancelVersion();
    void unavailableMemory();
    void plasmaFallback();
};

void SystemDataTest::distro_data()
{
    QTest::addColumn<QByteArray>("release");
    QTest::addColumn<QString>("expectedBanner");
    QTest::addColumn<QString>("expectedPretty");
    QTest::newRow("Fedora") << QByteArray("NAME=\"Fedora Linux\"\nVERSION_ID=43\nPRETTY_NAME=\"Fedora Linux 43 (KDE)\"\n")
                           << u"Fedora Linux 43"_s << u"Fedora Linux 43 (KDE)"_s;
    QTest::newRow("already-versioned") << QByteArray("NAME=\"Fedora Linux 43 (KDE)\"\nVERSION_ID=43\nPRETTY_NAME=Fedora\n")
                                      << u"Fedora Linux 43 (KDE)"_s << u"Fedora"_s;
    QTest::newRow("Ubuntu") << QByteArray("NAME=Ubuntu\nVERSION_ID=\"26.04\"\nPRETTY_NAME=\"Ubuntu 26.04 LTS\"\n")
                           << u"Ubuntu 26.04"_s << u"Ubuntu 26.04 LTS"_s;
    QTest::newRow("Debian") << QByteArray("NAME=\"Debian GNU/Linux\"\nVERSION_ID=13\nPRETTY_NAME=\"Debian GNU/Linux 13\"\n")
                           << u"Debian GNU/Linux 13"_s << u"Debian GNU/Linux 13"_s;
    QTest::newRow("Arch") << QByteArray("NAME=\"Arch Linux\"\nPRETTY_NAME=\"Arch Linux\"\n")
                         << u"Arch Linux"_s << u"Arch Linux"_s;
    QTest::newRow("CachyOS") << QByteArray("NAME=\"CachyOS Linux\"\nVERSION_ID=2026\nBUILD_ID=rolling\nPRETTY_NAME=CachyOS\n")
                            << u"CachyOS Linux"_s << u"CachyOS"_s;
    QTest::newRow("Tumbleweed") << QByteArray("NAME=\"openSUSE Tumbleweed\"\nVERSION_ID=20261120\nPRETTY_NAME=\"openSUSE Tumbleweed\"\n")
                               << u"openSUSE Tumbleweed"_s << u"openSUSE Tumbleweed"_s;
    QTest::newRow("NixOS") << QByteArray("NAME=NixOS\nVERSION_ID=\"26.05\"\nPRETTY_NAME=\"NixOS 26.05 (Yarara)\"\n")
                          << u"NixOS 26.05"_s << u"NixOS 26.05 (Yarara)"_s;
    QTest::newRow("Alpine") << QByteArray("NAME=\"Alpine Linux\"\nVERSION_ID=3.24.0\nPRETTY_NAME=\"Alpine Linux v3.24\"\n")
                           << u"Alpine Linux 3.24.0"_s << u"Alpine Linux v3.24"_s;
    QTest::newRow("escaped") << QByteArray("NAME=\"Example \\\"Edition\\\"\"\nPRETTY_NAME='Example Linux'\n")
                            << u"Example \"Edition\""_s << u"Example Linux"_s;
}

void SystemDataTest::distro()
{
    QFETCH(QByteArray, release);
    QFETCH(QString, expectedBanner);
    QFETCH(QString, expectedPretty);
    Fixture fixture;
    fixture.file(u"usr/lib/os-release"_s, release);
    fixture.file(u"proc/sys/kernel/osrelease"_s, "7.0.1-test\n");
    fixture.file(u"usr/share/wayland-sessions/plasma.desktop"_s,
                 "[Desktop Entry]\nName=Plasma\nX-KDE-PluginInfo-Version=6.8.3\n");
    const auto result = readMachineInfo(fixture.paths);
    QCOMPARE(result.bannerName, expectedBanner);
    QCOMPARE(result.prettyName, expectedPretty);
    QCOMPARE(result.kernelRelease, u"7.0.1-test"_s);
    QCOMPARE(result.plasmaVersion, u"6.8.3"_s);
    fixture.file(u"etc/os-release"_s, "NAME=Local\nPRETTY_NAME=Local\n");
    QCOMPARE(readMachineInfo(fixture.paths).bannerName, u"Local"_s);
}

void SystemDataTest::swaps_data()
{
    QTest::addColumn<QByteArray>("contents");
    QTest::addColumn<QString>("firstPath");
    QTest::addColumn<int>("count");
    QTest::newRow("empty") << QByteArray() << QString() << 0;
    QTest::newRow("zram") << QByteArray("/dev/zram0 partition 1024 0 10\n") << u"/dev/zram0"_s << 1;
    QTest::newRow("partition") << QByteArray("/dev/nvme0n1p2 partition 1024 0 -2\n") << u"/dev/nvme0n1p2"_s << 1;
    QTest::newRow("file") << QByteArray("/var/swap\\040file file 1024 0 -2\n") << u"/var/swap file"_s << 1;
    QTest::newRow("non-octal") << QByteArray("/var/swap\\+40file file 1024 0 -2\n") << u"/var/swap\\+40file"_s << 1;
    QTest::newRow("multiple") << QByteArray("/dev/zram0 partition 1024 0 10\n/swapfile file 1024 0 -2\n")
                             << u"/dev/zram0"_s << 2;
    QTest::newRow("malformed") << QByteArray("/swapfile file ? 0 -2\n") << QString() << -1;
}

void SystemDataTest::swaps()
{
    QFETCH(QByteArray, contents);
    QFETCH(QString, firstPath);
    QFETCH(int, count);
    Fixture fixture;
    fixture.file(u"proc/swaps"_s, SwapHeader + contents);
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    if (count < 0) {
        QVERIFY(!memory.swaps);
        return;
    }
    QVERIFY(memory.swaps);
    QCOMPARE(memory.swaps->size(), count);
    if (count > 0) {
        QCOMPARE(memory.swaps->front().path, firstPath);
        QCOMPARE(memory.swaps->front().kib, 1024);
    }
}

void SystemDataTest::systemdApps()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"my-browser"_s, "Browser");
    fixture.desktop(u"org.example.Paint"_s, "Paint");
    fixture.desktop(u"book_reader"_s, "Book Reader");
    fixture.desktop(u"folder/tool"_s, "Tool");
    fixture.desktop(u"hidden"_s, "Hidden", "Hidden=true\n", u"user-data"_s);
    fixture.desktop(u"hidden"_s, "Overridden");
    fixture.desktop(u"gnome-only"_s, "Gnome only", "OnlyShowIn=GNOME;\n");
    fixture.desktop(u"excluded"_s, "Excluded", "NoDisplay=true\n");
    fixture.desktop(u"dbus-example"_s, "D-Bus helper");
    fixture.desktop(u"autostart"_s, "Autostart");
    fixture.cgroup(u"app-my\\x2dbrowser@uuid.service"_s, "101\n102\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope"_s, "101\n0\nlost\n");
    fixture.cgroup(u"app-my\\x2dbrowser-550e8400-e29b-41d4-a716-446655440000.scope/child"_s, "103\n999\n");
    fixture.cgroup(u"app-flatpak-org.example.Paint-7.scope"_s, "104\n");
    fixture.cgroup(u"snap.book.reader.74e84b05-cf8b-46f6-938a-eae575c215a9.scope"_s, "105\n");
    fixture.cgroup(u"tools.slice/app-folder\\x2dtool.service"_s, "106\n");
    fixture.cgroup(u"app-hidden@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-gnome\\x2donly@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-excluded@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-autostart@autostart.service"_s, "200\n");
    fixture.cgroup(u"app-dbus-example@uuid.service"_s, "200\n");
    fixture.cgroup(u"app-unknown@uuid.service"_s, "200\n");
    fixture.pss(101, 100);
    fixture.pss(102, 200);
    fixture.pss(103, 300);
    fixture.pss(104, 400);
    fixture.pss(105, 500);
    fixture.file(u"proc/106/stat"_s, "106 (tool) S 1\n");
    fixture.pss(200, 900);

    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    QCOMPARE(memory.total, 10000);
    QCOMPARE(memory.available, 5000);
    QCOMPARE(memory.apps.size(), 5);
    QCOMPARE(memory.apps[0].id, u"book_reader"_s);
    QCOMPARE(memory.apps[0].kib, 500);
    QCOMPARE(memory.apps[1].id, u"my-browser"_s);
    QCOMPARE(memory.apps[1].icon, u"test-app"_s);
    QCOMPARE(memory.apps[1].kib, 600);
    QVERIFY(!memory.apps[1].partial);
    QCOMPARE(memory.apps[2].name, u"Linux"_s);
    QCOMPARE(memory.apps[2].kib, 3950);
    QVERIFY(memory.apps[2].partial);
    QCOMPARE(memory.apps[3].id, u"org.example.Paint"_s);
    QCOMPARE(memory.apps[3].kib, 400);
    QCOMPARE(memory.apps[4].id, u"folder-tool"_s);
    QVERIFY(!memory.apps[4].kib);
    QVERIFY(memory.apps[4].partial);

    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 9999 kB\n");
    QCOMPARE(readMemory(fixture.paths, u"Linux"_s).apps[2].kib, 0);
}

void SystemDataTest::processFallback()
{
    Fixture fixture;
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=env -u OLD_NAME TEST=1 \"/fixture/terminal window\" %U\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor %F\n");
    fixture.desktop(u"helper"_s, "Helper", "Exec=/fixture/helper\nNotShowIn=KDE;\n");
    fixture.proc(301, 1, u"/fixture/terminal window"_s, "terminal ) window");
    fixture.proc(302, 301, u"/fixture/editor"_s);
    fixture.proc(303, 302, u"/fixture/worker"_s);
    fixture.proc(304, 1, u"/fixture/editor (deleted)"_s);
    fixture.proc(305, 1, u"/fixture/helper"_s);
    fixture.pss(301, 100);
    fixture.pss(302, 200);
    fixture.pss(303, 300);
    fixture.pss(304, 400);
    fixture.pss(305, 500);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 3);
    QCOMPARE(apps[0].id, u"editor"_s);
    QCOMPARE(apps[0].kib, 400);
    QCOMPARE(apps[2].id, u"terminal"_s);
    QCOMPARE(apps[2].kib, 600);
    QCOMPARE(apps[0].controlExecutables.value(u"304"_s), u"/fixture/editor"_s);
    QCOMPARE(apps[2].controlExecutables.keys(), QStringList{u"301"_s});
}

void SystemDataTest::systemdAppInventory()
{
    Fixture fixture;
    fixture.desktop(u"background"_s, "Background", "Exec=/fixture/background\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.proc(100, 1, u"/fixture/background"_s);
    fixture.proc(101, 1, u"/fixture/editor"_s);
    fixture.pss(100, 5000);
    fixture.pss(101, 1200);

    const auto manager = fixture.paths.path(u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service"_s.arg(fixture.paths.uid));
    QVERIFY(QDir().mkpath(manager));
    const auto slice = QDir(manager).filePath(u"app.slice"_s);
    MemoryCollector collector(fixture.paths);
    const auto ids = [&] {
        QStringList result;
        for (const auto &app : collector.read(u"Linux"_s).apps) {
            result.append(app.id);
        }
        return result;
    };
    const QStringList systemOnly{QString()};
    const QStringList withEditor{u"editor"_s, QString()};
    QCOMPARE(ids(), systemOnly);
    QVERIFY(QDir().mkpath(slice));
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
    fixture.cgroup(u"app-unknown-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-unknown-101.scope"_s, {});
    fixture.cgroup(u"app-editor-101.scope"_s, "101\n");
    QCOMPARE(ids(), withEditor);
    fixture.cgroup(u"app-editor-101.scope"_s, {});
    QCOMPARE(ids(), systemOnly);
}

void SystemDataTest::launcherPrefixes_data()
{
    QTest::addColumn<QString>("unit");
    QTest::addColumn<QStringList>("entries");
    QTest::addColumn<QString>("expected");
    QTest::newRow("scope") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("service") << u"app-gnome-shell-firefox@id.service"_s
        << QStringList{u"firefox"_s} << u"firefox"_s;
    QTest::newRow("exact-id-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s, u"gnome-shell-firefox"_s} << u"gnome-shell-firefox"_s;
    QTest::newRow("longest-suffix-first") << u"app-gnome-shell-firefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"shell-firefox"_s} << u"shell-firefox"_s;
    QTest::newRow("escaped-id") << u"app-gnome-shell-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s, u"my-firefox"_s} << u"my-firefox"_s;
    QTest::newRow("escaped-dash-is-not-a-prefix") << u"app-my\\x2dfirefox-1234.scope"_s
        << QStringList{u"firefox"_s} << QString();
}

void SystemDataTest::launcherPrefixes()
{
    QFETCH(QString, unit);
    QFETCH(QStringList, entries);
    QFETCH(QString, expected);
    Fixture fixture;
    for (const auto &id : entries) {
        fixture.desktop(id, id.toUtf8(), "Exec=/fixture/launcher-wrapper\n");
    }
    fixture.proc(101, 1, u"/fixture/browser"_s);
    fixture.pss(101, 1200);
    fixture.cgroup(unit, "101\n");

    const auto apps = readMemory(fixture.paths, u"System"_s).apps;
    QCOMPARE(apps.size(), expected.isEmpty() ? 1 : 2);
    if (!expected.isEmpty()) {
        const auto row = std::ranges::find(apps, expected, &AppMemory::id);
        QVERIFY(row != apps.end());
        QCOMPARE(row->kib, 1200);
    }
}

void SystemDataTest::splitApplication()
{
    Fixture fixture;
    fixture.desktop(u"c++"_s, "C++");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.cgroup(u"app-c\\x2b\\x2b@123.service"_s, "100\n");
    fixture.cgroup(u"app-editor@abc.service"_s, "101\n");
    fixture.cgroup(u"app-org.chromium.Chromium-200.scope"_s, "200\n201\n202\n");
    fixture.proc(101, 200, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/editor"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 1, u"/fixture/other"_s);
    fixture.pss(100, 300);
    fixture.pss(101, 200);
    fixture.pss(200, 400);
    fixture.pss(201, 100);
    fixture.pss(202, 700);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 3);
    QCOMPARE(apps[0].id, u"c++"_s);
    QCOMPARE(apps[0].kib, 300);
    QCOMPARE(apps[1].id, u"editor"_s);
    QCOMPARE(apps[1].kib, 700);
}

void SystemDataTest::sharedExecutableAttribution()
{
    Fixture fixture;
    fixture.desktop(u"terminal"_s, "Terminal", "Exec=/fixture/terminal\n");
    fixture.cgroup(u"app-terminal-100.scope"_s, "100\n101\n");
    fixture.cgroup(u"arch-update-notification.service"_s, "200\n201\n");
    fixture.cgroup(u"app-unknown-300.scope"_s, "300\n301\n");
    fixture.proc(100, 1, u"/fixture/terminal"_s);
    fixture.proc(101, 100, u"/usr/bin/bash"_s);
    fixture.proc(200, 1, u"/usr/bin/bash"_s);
    fixture.proc(201, 200, u"/usr/bin/sleep"_s);
    fixture.proc(300, 1, u"/usr/bin/bash"_s);
    // A child split into another app scope still belongs to the terminal.
    fixture.proc(301, 101, u"/usr/bin/bash"_s);
    fixture.pss(100, 1000);
    fixture.pss(101, 100);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(300, 2000);
    fixture.pss(301, 100);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), 2);
    QCOMPARE(apps[1].id, u"terminal"_s);
    QCOMPARE(apps[1].kib, 1200);
}

void SystemDataTest::excludesDbusSubtree_data()
{
    QTest::addColumn<bool>("matchedAppScope");
    QTest::newRow("systemd-matching") << true;
    QTest::newRow("systemd-unmatched-only") << false;
}

void SystemDataTest::excludesDbusSubtree()
{
    QFETCH(bool, matchedAppScope);
    Fixture fixture;
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor\n");
    fixture.desktop(u"helper"_s, "Helper", "Exec=/fixture/helper\n");
    const auto dbus = u"nested.slice/app-dbus\\x2d:1.2\\x2dorg.example.Helper.slice/"_s;
    fixture.cgroup(dbus + u"dbus-:1.2-org.example.Helper@0.service"_s, "200\n");
    fixture.cgroup(dbus + u"nested.slice/app-helper-201.scope"_s, "201\n");
    fixture.cgroup(u"app-unknown-202.scope"_s, "202\n");
    if (matchedAppScope) {
        fixture.cgroup(u"app-editor-100.scope"_s, "100\n");
    }
    fixture.proc(100, 1, u"/fixture/editor"_s);
    fixture.proc(200, 1, u"/fixture/helper"_s);
    fixture.proc(201, 200, u"/fixture/helper"_s);
    fixture.proc(202, 200, u"/fixture/editor"_s);
    fixture.pss(100, 1200);
    fixture.pss(200, 3000);
    fixture.pss(201, 5000);
    fixture.pss(202, 2000);
    const auto apps = readMemory(fixture.paths, u"Linux"_s).apps;
    QCOMPARE(apps.size(), matchedAppScope ? 2 : 1);
    if (matchedAppScope) {
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].kib, 1200);
    }
}

void SystemDataTest::zombieAndCache()
{
    Fixture fixture;
    fixture.desktop(u"app"_s, "Old");
    fixture.cgroup(u"app-app-123.scope"_s, "100\n101\n");
    fixture.pss(100, 100);
    fixture.file(u"proc/101/stat"_s, "101 (child) Z 100 0 0\n");
    fixture.file(u"proc/101/smaps_rollup"_s, {});
    MemoryCollector collector(fixture.paths);
    const auto first = collector.read(u"Linux"_s).apps;
    QCOMPARE(first.size(), 2);
    QVERIFY(!first[0].partial);
    QVERIFY(!first[1].partial);
    QCOMPARE(first[1].name, u"Old"_s);
    fixture.desktop(u"app"_s, "Renamed application");
    const auto second = collector.read(u"Linux"_s).apps;
    QCOMPARE(second[1].name, u"Renamed application"_s);
}

void SystemDataTest::directoryCacheAndParser()
{
    Fixture fixture;
    // Exercise CRLF, extra trailing tokens, overflow, and negative values.
    fixture.file(u"proc/meminfo"_s,
                 "MemTotal: 10000 kB\r\n"
                 "MemAvailable: 6000 kB\r\n"
                 "Bogus: 10 kB extra\n"
                 "Negative: -5 kB\n");
    fixture.cgroup(u"app-later-100.scope"_s, "100\n");
    fixture.pss(100, 400);
    MemoryCollector collector(fixture.paths);
    // First read: applications directory does not exist yet.
    const auto before = collector.read(u"Linux"_s);
    QCOMPARE(before.total, 10000);
    QCOMPARE(before.available, 6000);
    QCOMPARE(before.apps.size(), 1);

    // Create applications directory and add a desktop file: cache must notice immediately.
    fixture.desktop(u"later"_s, "Later App", "Exec=/fixture/later\n");
    const auto afterAdd = collector.read(u"Linux"_s);
    QCOMPARE(afterAdd.apps.size(), 2);
    QCOMPARE(afterAdd.apps[0].id, u"later"_s);
    QCOMPARE(afterAdd.apps[0].kib, 400);

    // Also add a desktop file in a subdirectory and a process matching via cached launcher index.
    fixture.desktop(u"sub/tool"_s, "Sub Tool", "Exec=/fixture/subtool\n");
    fixture.cgroup(u"app-unknown-200.scope"_s, "200\n");
    fixture.proc(200, 1, u"/fixture/subtool"_s);
    fixture.file(u"proc/200/smaps_rollup"_s, "Pss: 300 kB\r\nPss_File: 500 kB\r\n");
    const auto afterSub = collector.read(u"Linux"_s);
    QCOMPARE(afterSub.apps.size(), 3);
    QCOMPARE(afterSub.apps[2].id, u"sub-tool"_s);
    QCOMPARE(afterSub.apps[2].kib, 300);

    // Remove the desktop file: cache must drop it on the next read.
    QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/later.desktop"_s)));
    const auto afterRemove = collector.read(u"Linux"_s);
    QCOMPARE(afterRemove.apps.size(), 2);
    QCOMPARE(afterRemove.apps[1].id, u"sub-tool"_s);
}

void SystemDataTest::launcherMetadataChanges_data()
{
    QTest::addColumn<bool>("systemd");
    QTest::newRow("unmatched-scope") << true;
    QTest::newRow("process-fallback") << false;
}

void SystemDataTest::launcherMetadataChanges()
{
    QFETCH(bool, systemd);
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10000 kB\nMemAvailable: 5000 kB\n");
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-old\n");
    if (systemd) {
        fixture.cgroup(u"app-unknown-100.scope"_s, "100\n");
    }
    fixture.proc(100, 1, u"/fixture/editor-old"_s);
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyVisible = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        QCOMPARE(apps.size(), 2);
        QCOMPARE(apps[0].id, u"editor"_s);
        QCOMPARE(apps[0].name, u"Editor"_s);
        QCOMPARE(apps[0].kib, 400);
        QCOMPARE(apps[1].kib, 4690);
    };
    verifyVisible();

    // Modify the desktop file in place, with no change to its directory.
    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    QVERIFY(QFile::remove(fixture.dir.filePath(u"proc/100/exe"_s)));
    fixture.proc(100, 1, u"/fixture/editor-replacement"_s);
    verifyVisible();

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\nHidden=true\n");
    const auto hidden = collector.read(u"System"_s).apps;
    QCOMPARE(hidden.size(), 1);
    QVERIFY(hidden[0].id.isEmpty());
    QCOMPARE(hidden[0].kib, 5000);

    fixture.desktop(u"editor"_s, "Editor", "Exec=/fixture/editor-replacement\n");
    verifyVisible();
}

void SystemDataTest::desktopLinkTargets_data()
{
    QTest::addColumn<bool>("lowerPriorityEntry");
    QTest::newRow("only-link") << false;
    QTest::newRow("with-system-entry") << true;
}

void SystemDataTest::desktopLinkTargets()
{
    QFETCH(bool, lowerPriorityEntry);
    Fixture fixture;
    const auto link = fixture.dir.filePath(u"user-data/applications/link.desktop"_s);
    const auto target = fixture.dir.filePath(u"external/target.desktop"_s);
    QVERIFY(QDir().mkpath(QFileInfo(link).absolutePath()));
    QVERIFY(QFile::link(target, link));
    if (lowerPriorityEntry) {
        fixture.desktop(u"link"_s, "Lower priority");
    }
    fixture.cgroup(u"app-link-100.scope"_s, "100\n");
    fixture.pss(100, 400);

    MemoryCollector collector(fixture.paths);
    const auto verifyUnavailable = [&] {
        const auto apps = collector.read(u"System"_s).apps;
        QCOMPARE(apps.size(), lowerPriorityEntry ? 2 : 1);
        if (lowerPriorityEntry) {
            QCOMPARE(apps[0].id, u"link"_s);
            QCOMPARE(apps[0].name, u"Lower priority"_s);
        }
    };
    verifyUnavailable();

    fixture.file(u"external/target.desktop"_s, "[Desktop Entry]\nType=Application\nName=Higher priority\n");
    const auto available = collector.read(u"System"_s).apps;
    QCOMPARE(available.size(), 2);
    QCOMPARE(available[0].id, u"link"_s);
    QCOMPARE(available[0].name, u"Higher priority"_s);
    QCOMPARE(available[0].kib, 400);

    QVERIFY(QFile::remove(target));
    verifyUnavailable();
}

void SystemDataTest::cancelVersion()
{
    Fixture fixture;
    fixture.file(u"plasmashell"_s, "#!/bin/sh\nexec sleep 10\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(u"plasmashell"_s);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    using namespace std::chrono_literals;
    for (const bool cancel : {false, true}) {
        QElapsedTimer elapsed;
        elapsed.start();
        std::stop_source stop;
        std::jthread cancelThread;
        if (cancel) {
            cancelThread = std::jthread([&] { std::this_thread::sleep_for(80ms); stop.request_stop(); });
        }
        QVERIFY(readMachineInfo(fixture.paths, stop.get_token()).plasmaVersion.isEmpty());
        QVERIFY(elapsed.elapsed() < (cancel ? 800 : 1000));
    }
}

void SystemDataTest::unavailableMemory()
{
    Fixture fixture;
    fixture.file(u"proc/meminfo"_s, "MemTotal: 10 GB\nMemAvailable: unknown kB\n");
    const auto memory = readMemory(fixture.paths, u"Linux"_s);
    QVERIFY(!memory.total);
    QVERIFY(!memory.available);
    QVERIFY(!memory.swaps);
    QCOMPARE(memory.apps.size(), 1);
    QVERIFY(!memory.apps.front().kib);
}

void SystemDataTest::plasmaFallback()
{
    Fixture fixture;
    const auto path = u"plasmashell"_s;
    fixture.file(path, "#!/bin/sh\n[ \"$1\" = --version ] && printf 'plasmashell 6.8.3\\n'\n");
    fixture.paths.plasmaShell = fixture.dir.filePath(path);
    QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
    QCOMPARE(readMachineInfo(fixture.paths).plasmaVersion, u"6.8.3"_s);
}

QTEST_GUILESS_MAIN(SystemDataTest)
#include "systemdata-test.moc"
