#include "aboutwindow.h"

#include <KIconLoader>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QLabel>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTreeView>
#include <QtTest>

#include <memory>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
struct Fixture {
    QTemporaryDir dir;
    About::SystemPaths paths{dir.path(), {dir.filePath(u"usr/share"_s)}, {u"KDE"_s}, getuid(), {}};

    void write(const QString &relative, const QByteArray &bytes)
    {
        QFile file(dir.filePath(relative));
        QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }

    void app(const QString &id, int pid, const QByteArray &name, const QByteArray &extra = {})
    {
        const auto slice = u"sys/fs/cgroup/user.slice/user-%1.slice/user@%1.service/app.slice/"_s.arg(paths.uid);
        write(slice + u"app-%1-123.scope/cgroup.procs"_s.arg(id), QByteArray::number(pid) + '\n');
        write(u"usr/share/applications/%1.desktop"_s.arg(id), "[Desktop Entry]\nType=Application\nName=" + name + '\n' + extra);
    }

    void pss(int pid, int kib)
    {
        write(u"proc/%1/smaps_rollup"_s.arg(pid), "Pss: " + QByteArray::number(kib) + " kB\n");
    }
};

QString plainTooltip(const QString &html)
{
    QTextDocument document;
    document.setHtml(html);
    return document.toPlainText();
}
}

class AboutWindowTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void refreshAndFocus()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.write(u"proc/meminfo"_s, "MemTotal: 67108864 kB\nMemAvailable: 40000000 kB\n");
        const auto icon = fixture.dir.filePath(u"icon.png"_s);
        QPixmap pixmap(16, 16);
        pixmap.fill(Qt::red);
        QVERIFY(pixmap.save(icon));
        fixture.app(u"files"_s, 100, "Files & Folders", "Icon=" + QFile::encodeName(icon) + '\n');
        fixture.pss(100, 1048575);

        About::AboutWindow window(fixture.paths);
        window.show();
        auto *view = window.findChild<QTreeView *>();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 2);
        QVERIFY(!view->hasFocus());
        const QPersistentModelIndex original(model->index(0, 0));
        QCOMPARE(original.data().toString(), u"Files & Folders"_s);
        QCOMPARE(plainTooltip(original.data(Qt::ToolTipRole).toString()), u"Files & Folders"_s);
        QCOMPARE(model->index(0, 1).data().toString(), u"1.0 GB"_s);
        const auto iconKey = original.data(Qt::DecorationRole).value<QIcon>().cacheKey();
        QVERIFY(iconKey != 0);
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        QSignalSpy reset(model, &QAbstractItemModel::modelReset);
        QTest::qWait(2200);
        QVERIFY(changes.isEmpty());

        view->setCurrentIndex(original);
        view->setFocus();
        window.hide();
        fixture.pss(100, 2 * 1048576);
        fixture.app(u"editor"_s, 101, "Editor");
        fixture.pss(101, 128);
        QTest::qWait(2200);
        QCOMPARE(model->rowCount(), 2);
        QVERIFY(changes.isEmpty());
        window.show();
        QTRY_COMPARE(model->rowCount(), 3);
        QCOMPARE(original.row(), 1);
        QCOMPARE(view->currentIndex(), QModelIndex(original));
        QCOMPARE(original.data(Qt::DecorationRole).value<QIcon>().cacheKey(), iconKey);
        QCOMPARE(model->index(original.row(), 1).data().toString(), u"2.0 GB"_s);
        QCOMPARE(reset.size(), 0);

        window.showMinimized();
        fixture.pss(100, 4 * 1048576);
        QTest::qWait(2200);
        QCOMPARE(model->index(original.row(), 1).data().toString(), u"2.0 GB"_s);
        window.showNormal();
        QTRY_COMPARE(model->index(original.row(), 1).data().toString(), u"4.0 GB"_s);
        window.hide();
        QVERIFY(QFile::remove(fixture.dir.filePath(u"usr/share/applications/editor.desktop"_s)));
        window.show();
        QTRY_COMPARE(model->rowCount(), 2);
        QCOMPARE(original.row(), 0);
        QCOMPARE(view->currentIndex(), QModelIndex(original));
        QCOMPARE(reset.size(), 0);
    }

    void layoutAndTooltips()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.write(u"etc/os-release"_s, "NAME=\"Example \\\"Edition\\\" with a long distribution name meant to exercise text fitting\"\n");
        const QByteArray release = "kernel-with-&-and-a-version-number-long-enough-to-need-a-tooltip-" + QByteArray(100, '1');
        fixture.write(u"proc/sys/kernel/osrelease"_s, release + '\n');
        const auto swaps = u"proc/swaps"_s;
        const QByteArray header = "Filename Type Size Used Priority\n";
        fixture.write(swaps, header + "/dev/zram0 partition 65000000 0 10\n");

        About::AboutWindow window(fixture.paths);
        QTest::qWait(80);
        auto *view = window.findChild<QTreeView *>();
        QCOMPARE(view->model()->rowCount(), 0);
        window.show();
        const auto labelNamed = [&](const QString &name) {
            const auto labels = window.findChildren<QLabel *>();
            const auto it = std::ranges::find_if(labels, [&](QLabel *label) { return label->accessibleName() == name; });
            return it == labels.end() ? nullptr : *it;
        };
        auto *swap = labelNamed(u"Virtual Memory"_s);
        QVERIFY(swap);
        QTRY_COMPARE(swap->text(), u"62.0 GB compressed (zram)"_s);
        QLabel *identity = nullptr;
        for (auto *label : window.findChildren<QLabel *>()) {
            if (plainTooltip(label->toolTip()) == u"Linux "_s + QString::fromLatin1(release)) {
                identity = label;
            }
        }
        QVERIFY(identity);
        QVERIFY(identity->text().endsWith(u'…'));
        QVERIFY(identity->fontMetrics().horizontalAdvance(identity->text()) <= identity->contentsRect().width());

        const int width = window.width();
        auto font = window.font();
        font.setPointSize(24);
        window.setFont(font);
        QTRY_VERIFY(window.width() > width);
        QTRY_COMPARE(swap->text(), u"62.0 GB compressed (zram)"_s);
        QVERIFY(identity->fontMetrics().horizontalAdvance(identity->text()) <= identity->contentsRect().width());
        fixture.write(swaps, header + "/var/swap\\040&\\0401 file 1024000 0 -2\n");
        QTRY_COMPARE(plainTooltip(swap->toolTip()), u"/var/swap & 1"_s);
    }

    void iconThemeChange()
    {
        Fixture fixture;
        const auto oldSearchPaths = QIcon::themeSearchPaths();
        const auto oldTheme = QIcon::themeName();
        const auto restoreTheme = qScopeGuard([&] {
            QIcon::setThemeSearchPaths(oldSearchPaths);
            QIcon::setThemeName(oldTheme);
        });

        const auto icon = [&](const QString &path, QColor color) {
            const auto file = fixture.dir.filePath(path);
            QVERIFY(QDir().mkpath(QFileInfo(file).absolutePath()));
            QPixmap pixmap(16, 16);
            pixmap.fill(color);
            QVERIFY(pixmap.save(file));
        };
        const QByteArray index = "[Icon Theme]\nName=Test\nDirectories=16x16/apps\n"
                                 "[16x16/apps]\nSize=16\nType=Fixed\nContext=Applications\n";
        fixture.write(u"first/index.theme"_s, index);
        fixture.write(u"second/index.theme"_s, index);
        icon(u"first/16x16/apps/application-x-executable.png"_s, Qt::red);
        icon(u"second/16x16/apps/application-x-executable.png"_s, Qt::green);
        icon(u"second/16x16/apps/about-test-theme-icon.png"_s, Qt::blue);
        icon(u"file.png"_s, Qt::yellow);

        QIcon::setThemeSearchPaths({fixture.dir.path()});
        QIcon::setThemeName(u"first"_s);
        fixture.app(u"theme"_s, 100, "A Named", "Icon=about-test-theme-icon\n");
        fixture.app(u"default"_s, 101, "B Default");
        fixture.app(u"file"_s, 102, "C File", "Icon=" + QFile::encodeName(fixture.dir.filePath(u"file.png"_s)) + '\n');
        for (int pid : {100, 101, 102}) {
            fixture.pss(pid, 128);
        }

        About::AboutWindow window(fixture.paths);
        window.show();
        auto *view = window.findChild<QTreeView *>();
        auto *model = view->model();
        QTRY_COMPARE(model->rowCount(), 4);
        const auto decoration = [&](int row) { return model->index(row, 0).data(Qt::DecorationRole).value<QIcon>(); };
        const auto color = [&](int row) { return decoration(row).pixmap(16).toImage().pixelColor(8, 8); };
        QCOMPARE(color(0), QColor(Qt::red));
        QCOMPARE(color(1), QColor(Qt::red));
        QCOMPARE(color(2), QColor(Qt::yellow));

        const auto fileKey = decoration(2).cacheKey();
        QSignalSpy changes(model, &QAbstractItemModel::dataChanged);
        QSignalSpy resets(model, &QAbstractItemModel::modelReset);
        const QPersistentModelIndex current(model->index(0, 0));
        view->setCurrentIndex(current);
        QIcon::setThemeName(u"second"_s);
        QEvent themeChange(QEvent::ThemeChange);
        QCoreApplication::sendEvent(qApp, &themeChange);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::blue), 1000);
        QCOMPARE(color(1), QColor(Qt::green));
        QCOMPARE(decoration(2).cacheKey(), fileKey);
        QCOMPARE(view->currentIndex(), QModelIndex(current));
        QVERIFY(resets.isEmpty());
        QCOMPARE(changes.size(), 2);
        for (const auto &change : changes) {
            QCOMPARE(change[2].value<QList<int>>(), QList<int>{Qt::DecorationRole});
        }

        QIcon::setThemeName(u"first"_s);
        QEvent styleChange(QEvent::StyleChange);
        QCoreApplication::sendEvent(&window, &styleChange);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::red), 1000);
        QCOMPARE(color(1), QColor(Qt::red));
        QCOMPARE(decoration(2).cacheKey(), fileKey);

        QIcon::setThemeName(u"second"_s);
        // Exercise the process-local signal without broadcasting to the session.
        Q_EMIT KIconLoader::global()->iconChanged(KIconLoader::Desktop);
        QTRY_COMPARE_WITH_TIMEOUT(color(0), QColor(Qt::blue), 1000);
        QCOMPARE(color(1), QColor(Qt::green));
        QCOMPARE(decoration(2).cacheKey(), fileKey);
    }

    void closesDuringVersionProbe()
    {
        Fixture fixture;
        fixture.write(u"plasmashell"_s, "#!/bin/sh\nprintf '%s' \"$$\" > \"$0.pid\"\nexec sleep 10\n");
        fixture.paths.plasmaShell = fixture.dir.filePath(u"plasmashell"_s);
        QVERIFY(QFile::setPermissions(fixture.paths.plasmaShell, QFileDevice::ReadOwner | QFileDevice::ExeOwner));
        auto window = std::make_unique<About::AboutWindow>(fixture.paths);
        window->show();
        QFile pidFile(fixture.paths.plasmaShell + u".pid"_s);
        QTRY_VERIFY(pidFile.size() > 0);
        QVERIFY(pidFile.open(QIODevice::ReadOnly));
        const auto procPath = u"/proc/"_s + QString::fromLatin1(pidFile.readAll());
        QElapsedTimer elapsed;
        elapsed.start();
        window.reset();
        QVERIFY(elapsed.elapsed() < 800);
        QVERIFY(!QFileInfo::exists(procPath));
    }

    void saturatingSwapTotal()
    {
        QLocale::setDefault(QLocale::c());
        Fixture fixture;
        fixture.write(u"proc/swaps"_s,
                      "Filename Type Size Used Priority\n"
                      "/swap1 file 18446744073709551615 0 -2\n"
                      "/swap2 file 100 0 -3\n");
        About::AboutWindow window(fixture.paths);
        window.show();
        QLabel *swap = nullptr;
        for (auto *label : window.findChildren<QLabel *>()) {
            if (label->accessibleName() == u"Virtual Memory"_s) {
                swap = label;
            }
        }
        QVERIFY(swap);
        QTRY_VERIFY(swap->text().contains(u"GB"_s));
        QVERIFY(!swap->text().startsWith(u"0.1 MB"_s));
        QVERIFY(swap->text().contains(u"on 2"_s));
    }
};

QTEST_MAIN(AboutWindowTest)
#include "aboutwindow-test.moc"
