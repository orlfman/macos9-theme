// SPDX-FileCopyrightText: 2026 ChathurangaBW
// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by the Platinum theme on 2026-11-30, 2026-12-01 and 2026-12-02.

#include "appmenumodel.h"
#include "appmenuapplet.h"
#include <KPluginMetaData>
#include <QApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include "dbusmenushortcut_p.h"
#include "dbusmenutypes_p.h"

#include <QAction>
#include <QActionGroup>
#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QElapsedTimer>
#include <QEvent>
#include <QIcon>
#include <QMenu>
#include <QLineEdit>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QVariant>
#include <QWidgetAction>

#include <algorithm>
#include <ctime>
#include <malloc.h>

#include "dbusmenuimporter.h"

namespace
{
constexpr auto menuPath = "/com/example/GlobalMenu";
constexpr auto menuInterface = "com.canonical.dbusmenu";

DBusMenuLayoutItem item(int id, const QString &label, bool submenu = false)
{
    DBusMenuLayoutItem result;
    result.id = id;
    result.properties.insert(QStringLiteral("label"), label);
    result.properties.insert(QStringLiteral("visible"), true);
    result.properties.insert(QStringLiteral("enabled"), true);
    if (submenu) {
        result.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    }
    return result;
}

QString plainLabel(QString text)
{
    text.remove(QLatin1Char('&'));
    return text;
}

class FakeMenuObject final : public QDBusVirtualObject
{
public:
    struct Event {
        int id = -1;
        QString name;
    };

    QString introspect(const QString &path) const override
    {
        Q_UNUSED(path)
        return QStringLiteral(R"XML(
  <interface name="com.canonical.dbusmenu">
    <method name="GetLayout">
      <arg direction="in" type="i" name="parentId"/>
      <arg direction="in" type="i" name="recursionDepth"/>
      <arg direction="in" type="as" name="propertyNames"/>
      <arg direction="out" type="u" name="revision"/>
      <arg direction="out" type="(ia{sv}av)" name="layout"/>
    </method>
    <method name="AboutToShow">
      <arg direction="in" type="i" name="id"/>
      <arg direction="out" type="b" name="needUpdate"/>
    </method>
    <method name="Event">
      <arg direction="in" type="i" name="id"/>
      <arg direction="in" type="s" name="eventId"/>
      <arg direction="in" type="v" name="data"/>
      <arg direction="in" type="u" name="timestamp"/>
    </method>
    <signal name="LayoutUpdated">
      <arg type="u" name="revision"/>
      <arg type="i" name="parentId"/>
    </signal>
    <signal name="ItemsPropertiesUpdated">
      <arg type="a(ia{sv})" name="updatedProps"/>
      <arg type="a(ias)" name="removedProps"/>
    </signal>
  </interface>
)XML");
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.interface() != QLatin1String(menuInterface)) {
            return false;
        }

        if (message.member() == QLatin1String("GetLayout")) {
            ++getLayoutCalls;
            const int parentId = message.arguments().at(0).toInt();
            DBusMenuLayoutItem root;
            root.id = parentId;
            if (parentId == 0) {
                if (includeRoot) {
                    if (includeFile) {
                        root.children.append(item(1, QStringLiteral("_File"), true));
                    }
                    auto about = item(2, aboutLabel);
                    about.properties.insert(aboutProperties);
                    root.children.append(about);
                }
            } else if (parentId == 1 && includeOpen) {
                if (replaceSubmenuItems) {
                    root.children.append(item(11, QStringLiteral("_Save")));
                    root.children.append(item(12, QStringLiteral("_Export the selected documents to another directory")));
                } else {
                    root.children.append(item(10, QStringLiteral("_Open")));
                }
            }
            const quint32 revision = parentId == 1 ? fileLayoutRevision : 1u;
            auto reply = message.createReply({QVariant::fromValue(revision), QVariant::fromValue(root)});
            if (holdNextFileLayout && parentId == 1) {
                holdNextFileLayout = false;
                message.setDelayedReply(true);
                heldFileLayoutReply = reply;
            } else if (delayFileLayout && parentId == 1) {
                message.setDelayedReply(true);
                QTimer::singleShot(40, this, [connection, reply] { connection.send(reply); });
            } else {
                connection.send(reply);
            }
            return true;
        }

        if (message.member() == QLatin1String("AboutToShow")) {
            aboutToShowIds.append(message.arguments().at(0).toInt());
            auto reply = message.createReply(QVariant(aboutToShowNeedUpdate));
            if (holdFileAboutToShow && message.arguments().at(0).toInt() == 1) {
                message.setDelayedReply(true);
                heldReply = reply;
            } else {
                connection.send(reply);
            }
            return true;
        }

        if (message.member() == QLatin1String("Event")) {
            events.append({message.arguments().at(0).toInt(), message.arguments().at(1).toString()});
            connection.send(message.createReply());
            return true;
        }

        return false;
    }

    bool hasEvent(int id, const QString &name) const
    {
        for (const Event &event : events) {
            if (event.id == id && event.name == name) {
                return true;
            }
        }
        return false;
    }

    QString aboutLabel = QStringLiteral("_About");
    QVariantMap aboutProperties;
    bool holdFileAboutToShow = false;
    bool aboutToShowNeedUpdate = false;
    QDBusMessage heldReply;
    quint32 fileLayoutRevision = 1u;
    bool holdNextFileLayout = false;
    QDBusMessage heldFileLayoutReply;
    int getLayoutCalls = 0;
    bool includeRoot = true;
    bool includeFile = true;
    bool delayFileLayout = false;
    bool includeOpen = true;
    bool replaceSubmenuItems = false;
    QList<int> aboutToShowIds;
    QList<Event> events;
};
}

class AppMenuModelTest final : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void fallbackApplicationFallback();
    void reusedItemIdResetsAndRecreatesAction();
    void iconSourceRemoval_data();
    void iconSourceRemoval();
    void searchStripsMnemonicsAndKeepsLiteralAmpersands();
    void destroyedSearchAction();
    void firefoxRenumberKeepsOpenMenu();
    void unknownIdWithoutRenumber_data();
    void unknownIdWithoutRenumber();
    void renumberCost();
    void renumberEdgeCases_data();
    void renumberEdgeCases();
};

void AppMenuModelTest::fallbackApplicationFallback()
{
    // Register the exporter on a dedicated bus connection so QtDBus routes
    // calls through dbus-daemon rather than its same-connection localMessage
    // shortcut, where QDBusMessage::createReply() populates localReply and
    // bypasses setDelayedReply(true) (#424, #428, #430).
    const QString exporterConnectionName = QStringLiteral("FakeMenuExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(exporterConnectionName);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, exporterConnectionName);
    QVERIFY(connection.isConnected());

    FakeMenuObject fakeMenu;
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &fakeMenu, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    QVERIFY(model.menuAvailable());
    QVERIFY(model.usingDesktopFallback());
    QCOMPARE(model.rowCount(), 7);

    // This is a model/importer integration test, not an active-window test.
    // In a headless session LibTaskManager has no real active task and may emit
    // changes that correctly select the desktop fallback. Isolate those live
    // signals before manually injecting the fake application's menu source.
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);

    const QStringList desktopHeadings = {
        QStringLiteral("File"),
        QStringLiteral("Edit"),
        QStringLiteral("View"),
        QStringLiteral("Go"),
        QStringLiteral("Tools"),
        QStringLiteral("Settings"),
        QStringLiteral("Help"),
    };
    for (int row = 0; row < desktopHeadings.size(); ++row) {
        QCOMPARE(plainLabel(model.data(model.index(row, 0), AppMenuModel::MenuRole).toString()), desktopHeadings.at(row));
    }

    // Use the connection's unique service name for a same-process fixture.
    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));

    QTRY_VERIFY_WITH_TIMEOUT(fakeMenu.getLayoutCalls > 0, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(model.rowCount() >= 2, 5000);
    QCOMPARE(plainLabel(model.data(model.index(0, 0), AppMenuModel::MenuRole).toString()), QStringLiteral("File"));
    QCOMPARE(plainLabel(model.data(model.index(1, 0), AppMenuModel::MenuRole).toString()), QStringLiteral("About"));

    QAction *fileAction = model.data(model.index(0, 0), AppMenuModel::ActionRole).value<QAction *>();
    QVERIFY(fileAction);
    QVERIFY(fileAction->menu());
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().size(), 1, 5000);

    QAction *openAction = fileAction->menu()->actions().constFirst();
    QCOMPARE(openAction->text(), QStringLiteral("&Open"));
    openAction->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(fakeMenu.hasEvent(10, QStringLiteral("clicked")), 5000);

    QAction *aboutAction = model.data(model.index(1, 0), AppMenuModel::ActionRole).value<QAction *>();
    QVERIFY(aboutAction);
    QVERIFY(!aboutAction->menu());
    aboutAction->trigger();
    QTRY_VERIFY_WITH_TIMEOUT(fakeMenu.hasEvent(2, QStringLiteral("clicked")), 5000);

    // Exercise the production search code even with an offscreen test platform.
    model.initializeSearch();
    auto *searchBar = model.m_searchMenu->findChild<QLineEdit *>();
    QVERIFY(searchBar);
    searchBar->setText(QStringLiteral("Open"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);

    // Replacing submenu items while open must never reset top-level bar rows or
    // transiently drop the open menu's action count to zero (#418).
    struct NeverEmptyFilter final : QObject {
        QMenu *menu = nullptr;
        bool sawEmpty = false;
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (watched == menu && event->type() == QEvent::ActionRemoved && menu->actions().isEmpty()) {
                sawEmpty = true;
            }
            return false;
        }
    } neverEmpty;
    neverEmpty.menu = fileAction->menu();
    fileAction->menu()->installEventFilter(&neverEmpty);

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    fakeMenu.replaceSubmenuItems = true;
    auto changed = QDBusMessage::createSignal(QString::fromLatin1(menuPath),
        QString::fromLatin1(menuInterface), QStringLiteral("LayoutUpdated"));
    changed.setArguments({QVariant::fromValue(2u), 1});
    QVERIFY(connection.send(changed));
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().size(), 2, 5000);
    QVERIFY(!neverEmpty.sawEmpty);
    QCOMPARE(resetSpy.count(), 0);
    QTRY_VERIFY_WITH_TIMEOUT(model.m_currentSearchActions.isEmpty(), 5000);
    fileAction->menu()->removeEventFilter(&neverEmpty);

    searchBar->setText(QStringLiteral("Save"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QPointer<QAction> removedAction = fileAction->menu()->actions().constFirst();
    fakeMenu.includeOpen = false;
    changed.setArguments({QVariant::fromValue(3u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY_WITH_TIMEOUT(removedAction.isNull(), 5000);
    QTRY_VERIFY_WITH_TIMEOUT(model.m_currentSearchActions.isEmpty(), 5000);
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(QMetaObject::invokeMethod(searchBar, "returnPressed"));

    AppMenuApplet applet(nullptr, KPluginMetaData::fromJsonFile(QStringLiteral(METADATA_FILE)), {});
    applet.setModel(&model);
    QQuickWindow window;
    QQuickItem context(window.contentItem());
    context.setSize(QSizeF(80, 20));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    // The exporter has not advertised any children. The same popup and input
    // grab must survive an intermediate empty LayoutUpdated (#430) as well as
    // the asynchronous first population (#424, #428).
    QVERIFY(fileAction->menu()->isEmpty());
    fakeMenu.includeOpen = false;
    fakeMenu.holdFileAboutToShow = true;
    fakeMenu.aboutToShowNeedUpdate = false;
    const auto screen = window.screen()->availableGeometry();
    context.setX(screen.width());
    context.setY(screen.height());
    applet.trigger(&context, 0);
    QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QVERIFY(popup && popup->isVisible());
    const QSize loadingSize = popup->size();
    QTRY_COMPARE(fakeMenu.heldReply.type(), QDBusMessage::ReplyMessage);
    const int layoutsBeforeEmptySignal = fakeMenu.getLayoutCalls;
    changed.setArguments({QVariant::fromValue(3u), 1});
    QVERIFY(connection.send(changed)); // Intermediate empty LayoutUpdated while AboutToShow is held (#430).
    QTRY_VERIFY(fakeMenu.getLayoutCalls > layoutsBeforeEmptySignal);
    QTest::qWait(20);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QCOMPARE(popup->actions().size(), 1);
    QVERIFY(!popup->actions().constFirst()->isEnabled());

    fakeMenu.includeOpen = true;
    changed.setArguments({QVariant::fromValue(4u), 1});
    QVERIFY(connection.send(changed)); // Populated LayoutUpdated before AboutToShow returns.
    QTRY_COMPARE(popup->actions().size(), 2);
    if (QGuiApplication::platformName() == QStringLiteral("offscreen")) {
        QTRY_VERIFY(popup->width() > loadingSize.width() && popup->height() > loadingSize.height());
        QVERIFY(screen.contains(popup->geometry()));
    }
    fakeMenu.holdFileAboutToShow = false;
    QVERIFY(connection.send(fakeMenu.heldReply));
    QCOMPARE(popup->actions().constFirst()->text(), QStringLiteral("&Save"));
    QCOMPARE(applet.currentIndex(), 0);
    QTRY_VERIFY(fakeMenu.hasEvent(1, QStringLiteral("opened")));
    const auto requests = fakeMenu.aboutToShowIds;
    for (int i = 0; i < 10; ++i) {
        model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    }
    changed.setArguments({QVariant::fromValue(4u), 0});
    for (int i = 0; i < 3; ++i) {
        fakeMenu.aboutLabel = QStringLiteral("About %1").arg(i);
        QVERIFY(connection.send(changed));
        QTRY_COMPARE(model.index(1, 0).data(AppMenuModel::MenuRole).toString(), fakeMenu.aboutLabel);
        QCOMPARE(applet.currentIndex(), 0);
        QVERIFY(popup->isVisible());
    }
    QCOMPARE(fakeMenu.aboutToShowIds, requests);
    QCOMPARE(resetSpy.count(), 0);
    QSignalSpy changedSpy(&model, &QAbstractItemModel::dataChanged);
    fileAction->setText(QStringLiteral("File renamed"));
    QCOMPARE(changedSpy.count(), 1);
    fakeMenu.aboutLabel = QStringLiteral("_About");
    QPointer<QAction> save = popup->actions().constFirst();
    for (int i = 0; i < 30; ++i) {
        searchBar->setText(i % 2 ? QStringLiteral("Save") : QStringLiteral("Sav"));
        QCOMPARE(model.m_currentSearchActions.size(), 1);
    }

    fakeMenu.includeFile = false;
    changed.setArguments({QVariant::fromValue(4u), 0});
    QVERIFY(connection.send(changed));
    QTRY_COMPARE(plainLabel(model.index(0, 0).data(AppMenuModel::MenuRole).toString()), QStringLiteral("About"));
    QTRY_VERIFY(save.isNull());
    QVERIFY(model.m_currentSearchActions.isEmpty());
    QVERIFY(popup);
    QTRY_VERIFY(!popup->isVisible());
    QCOMPARE(applet.currentIndex(), -1);

    fakeMenu.includeFile = true;
    fakeMenu.includeOpen = false;
    QVERIFY(connection.send(changed));
    QTRY_COMPARE(plainLabel(model.index(0, 0).data(AppMenuModel::MenuRole).toString()), QStringLiteral("File"));
    QCoreApplication::sendPostedEvents(&model, QEvent::MetaCall);
    applet.trigger(&context, 0);
    QCOMPARE(applet.currentIndex(), 0);
    // A truly empty reply keeps the menu open with a disabled "(Empty)" line
    // instead of closing it right after "Loading…".
    QTRY_VERIFY(popup->actions().size() == 1 && popup->actions().constFirst()->text() == QStringLiteral("(Empty)"));
    QVERIFY(!popup->actions().constFirst()->isEnabled());
    QVERIFY(popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    popup->hide();
    QTRY_COMPARE(applet.currentIndex(), -1);
    QTRY_VERIFY(fakeMenu.hasEvent(1, QStringLiteral("closed")));
    // "(Empty)" is removed on close. File was re-added above, so look it up again.
    QAction *currentFile = model.data(model.index(0, 0), AppMenuModel::ActionRole).value<QAction *>();
    QVERIFY(currentFile && currentFile->menu() && currentFile->menu()->isEmpty());

    // Intermediate empty LayoutUpdated followed by AboutToShow(needUpdate=true)
    // populating the submenu must also keep the popup open (#430).
    fakeMenu.heldReply = QDBusMessage();
    fakeMenu.holdFileAboutToShow = true;
    fakeMenu.aboutToShowNeedUpdate = true;
    applet.trigger(&context, 0);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QTRY_COMPARE(fakeMenu.heldReply.type(), QDBusMessage::ReplyMessage);
    const int layoutsBeforeSecondEmpty = fakeMenu.getLayoutCalls;
    changed.setArguments({QVariant::fromValue(5u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY(fakeMenu.getLayoutCalls > layoutsBeforeSecondEmpty);
    QTest::qWait(20);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    fakeMenu.includeOpen = true;
    fakeMenu.holdFileAboutToShow = false;
    fakeMenu.aboutToShowNeedUpdate = false;
    QVERIFY(connection.send(fakeMenu.heldReply));
    QTRY_COMPARE(popup->actions().size(), 2);
    QVERIFY(popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    popup->hide();
    QCOMPARE(applet.currentIndex(), -1);
    fakeMenu.includeOpen = false;
    changed.setArguments({QVariant::fromValue(6u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY(model.index(0, 0).data(AppMenuModel::ActionRole).value<QAction *>()->menu()->isEmpty());

    // Out-of-order older GetLayout reply must not erase a newer populated popup (#431).
    fakeMenu.fileLayoutRevision = 3u;
    fakeMenu.holdNextFileLayout = true;
    fakeMenu.heldFileLayoutReply = QDBusMessage();
    applet.trigger(&context, 0);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QTRY_COMPARE(fakeMenu.heldFileLayoutReply.type(), QDBusMessage::ReplyMessage);
    const QDBusMessage staleEmptyRev3 = fakeMenu.heldFileLayoutReply;

    fakeMenu.includeOpen = true;
    fakeMenu.fileLayoutRevision = 4u;
    changed.setArguments({QVariant::fromValue(4u), 1});
    QVERIFY(connection.send(changed));
    QTRY_COMPARE(popup->actions().size(), 2);
    QCOMPARE(popup->actions().constFirst()->text(), QStringLiteral("&Save"));

    QVERIFY(connection.send(staleEmptyRev3));
    QTest::qWait(30);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QCOMPARE(popup->actions().size(), 2);
    QCOMPARE(popup->actions().constFirst()->text(), QStringLiteral("&Save"));
    popup->hide();
    QCOMPARE(applet.currentIndex(), -1);

    // A stale loading reply arriving after a newer empty layout must still finish
    // and dismiss the Loading placeholder rather than leaving it stuck (#431).
    fakeMenu.includeOpen = false;
    fakeMenu.fileLayoutRevision = 5u;
    changed.setArguments({QVariant::fromValue(5u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY(model.index(0, 0).data(AppMenuModel::ActionRole).value<QAction *>()->menu()->isEmpty());

    fakeMenu.holdNextFileLayout = true;
    fakeMenu.heldFileLayoutReply = QDBusMessage();
    applet.trigger(&context, 0);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QTRY_COMPARE(fakeMenu.heldFileLayoutReply.type(), QDBusMessage::ReplyMessage);
    const QDBusMessage staleLoadingRev5 = fakeMenu.heldFileLayoutReply;

    fakeMenu.fileLayoutRevision = 6u;
    const int layoutsBeforeEmptyRev6 = fakeMenu.getLayoutCalls;
    changed.setArguments({QVariant::fromValue(6u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY(fakeMenu.getLayoutCalls > layoutsBeforeEmptyRev6);
    QTest::qWait(20);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);

    QVERIFY(connection.send(staleLoadingRev5));
    // "Loading…" is finished, not stuck; the open empty menu shows "(Empty)"
    // like any empty layout (#442) and stays open until closed.
    QTRY_VERIFY(popup->actions().size() == 1 && popup->actions().constFirst()->text() == QStringLiteral("(Empty)"));
    QCOMPARE(applet.currentIndex(), 0);
    popup->hide();
    QTRY_COMPARE(applet.currentIndex(), -1);

    // Out-of-order replies with an unchanged revision (constant-revision exporter)
    // must also preserve the newer request's populated popup (#431).
    fakeMenu.holdNextFileLayout = true;
    fakeMenu.heldFileLayoutReply = QDBusMessage();
    applet.trigger(&context, 0);
    QVERIFY(popup && popup->isVisible());
    QTRY_COMPARE(fakeMenu.heldFileLayoutReply.type(), QDBusMessage::ReplyMessage);
    const QDBusMessage staleSameRev6 = fakeMenu.heldFileLayoutReply;

    fakeMenu.includeOpen = true;
    changed.setArguments({QVariant::fromValue(6u), 1});
    QVERIFY(connection.send(changed));
    QTRY_COMPARE(popup->actions().size(), 2);

    QVERIFY(connection.send(staleSameRev6));
    QTest::qWait(30);
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 0);
    QCOMPARE(popup->actions().size(), 2);
    popup->hide();
    QCOMPARE(applet.currentIndex(), -1);

    fakeMenu.includeOpen = false;
    fakeMenu.fileLayoutRevision = 7u;
    changed.setArguments({QVariant::fromValue(7u), 1});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY(model.index(0, 0).data(AppMenuModel::ActionRole).value<QAction *>()->menu()->isEmpty());

    // Dismissing a pending open must not reopen it when the reply arrives.
    fakeMenu.delayFileLayout = true;
    fakeMenu.includeOpen = true;
    applet.trigger(&context, 0);
    QCOMPARE(applet.currentIndex(), 0);
    popup->hide();
    auto *restored = model.index(0, 0).data(AppMenuModel::ActionRole).value<QAction *>()->menu();
    QTRY_COMPARE(restored->actions().size(), 2);
    QCOMPARE(applet.currentIndex(), -1);
    QVERIFY(!popup->isVisible());

    applet.setView(AppMenuApplet::CompactView);
    applet.trigger(&context, 0);
    QTRY_VERIFY(fakeMenu.hasEvent(0, QStringLiteral("opened")));
    QCOMPARE(applet.currentIndex(), 0);
    model.m_menu->hide();
    QTRY_VERIFY(fakeMenu.hasEvent(0, QStringLiteral("closed")));
    QCOMPARE(applet.currentIndex(), -1);

    // A live exporter can remove the entire top-level menu and repopulate
    // it without changing the service, object path or focused window.
    fakeMenu.includeRoot = false;
    changed.setArguments({QVariant::fromValue(4u), 0});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY_WITH_TIMEOUT(model.usingDesktopFallback(), 5000);
    QCOMPARE(model.rowCount(), 7);

    fakeMenu.includeRoot = true;
    changed.setArguments({QVariant::fromValue(5u), 0});
    QVERIFY(connection.send(changed));
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback(), 5000);
    QCOMPARE(model.rowCount(), 3);

    model.updateApplicationMenu(QString(), QString());
    QTRY_VERIFY_WITH_TIMEOUT(model.usingDesktopFallback(), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(model.rowCount(), 7, 5000);
}

void AppMenuModelTest::reusedItemIdResetsAndRecreatesAction()
{
    DBusMenuTypes_register();
    qDBusRegisterMetaType<DBusMenuShortcut>();

    struct DynamicMenuExporter final : public QDBusVirtualObject {
        QMap<int, QList<DBusMenuLayoutItem>> layouts;
        quint32 revision = 1u;

        QString introspect(const QString &) const override
        {
            return {};
        }

        bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
        {
            if (message.interface() != QLatin1String(menuInterface)) {
                return false;
            }
            if (message.member() == QLatin1String("GetLayout")) {
                const int parentId = message.arguments().at(0).toInt();
                DBusMenuLayoutItem root;
                root.id = parentId;
                root.children = layouts.value(parentId);
                connection.send(message.createReply({QVariant::fromValue(revision), QVariant::fromValue(root)}));
                return true;
            }
            if (message.member() == QLatin1String("AboutToShow")) {
                connection.send(message.createReply(QVariant(false)));
                return true;
            }
            if (message.member() == QLatin1String("Event")) {
                connection.send(message.createReply());
                return true;
            }
            return false;
        }
    };

    const auto makeItem = [](int id, const QVariantMap &props) {
        DBusMenuLayoutItem result;
        result.id = id;
        result.properties = props;
        return result;
    };
    const auto makeShortcut = [](const QStringList &keys) {
        DBusMenuShortcut shortcut;
        shortcut << keys;
        return QVariant::fromValue(shortcut);
    };

    const QString exporterConnectionName = QStringLiteral("ReuseMenuExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(exporterConnectionName);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, exporterConnectionName);
    QVERIFY(connection.isConnected());

    DynamicMenuExporter exporter;
    exporter.layouts[0] = {
        makeItem(1, {{QStringLiteral("label"), QStringLiteral("_File")}, {QStringLiteral("children-display"), QStringLiteral("submenu")}}),
    };
    exporter.layouts[1] = {
        makeItem(10,
                 {{QStringLiteral("label"), QStringLiteral("Cu_t")},
                  {QStringLiteral("enabled"), false},
                  {QStringLiteral("visible"), false},
                  {QStringLiteral("shortcut"), makeShortcut({QStringLiteral("Control"), QStringLiteral("S")})},
                  {QStringLiteral("icon-name"), QStringLiteral("edit-cut")}}),
        makeItem(11,
                 {{QStringLiteral("label"), QStringLiteral("Wrap")},
                  {QStringLiteral("toggle-type"), QStringLiteral("checkmark")},
                  {QStringLiteral("toggle-state"), 1}}),
        makeItem(12, {{QStringLiteral("label"), QStringLiteral("Plain")}}),
        makeItem(13, {{QStringLiteral("type"), QStringLiteral("separator")}}),
        makeItem(14, {{QStringLiteral("label"), QStringLiteral("P_aste")}}),
    };

    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);

    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback(), 5000);
    auto *fileAction = model.data(model.index(0, 0), AppMenuModel::ActionRole).value<QAction *>();
    QVERIFY(fileAction && fileAction->menu());
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().size(), 5, 5000);

    const auto initialActions = fileAction->menu()->actions();
    QCOMPARE(initialActions.at(0)->text(), QStringLiteral("Cu&t"));
    QVERIFY(!initialActions.at(0)->isEnabled());
    QVERIFY(!initialActions.at(0)->isVisible());
    QCOMPARE(initialActions.at(0)->shortcut(), QKeySequence(QStringLiteral("Ctrl+S")));
    QVERIFY(!initialActions.at(0)->property("_dbusmenu_icon_name").toString().isEmpty());
    QVERIFY(initialActions.at(1)->isCheckable());
    QVERIFY(initialActions.at(1)->isChecked());
    QVERIFY(!initialActions.at(2)->menu());
    QVERIFY(initialActions.at(3)->isSeparator());
    QVERIFY(!initialActions.at(4)->isSeparator());

    auto sendLayoutUpdated = [&](quint32 rev, int parentId) {
        exporter.revision = rev;
        auto signal = QDBusMessage::createSignal(QString::fromLatin1(menuPath),
                                                 QString::fromLatin1(menuInterface),
                                                 QStringLiteral("LayoutUpdated"));
        signal.setArguments({QVariant::fromValue(rev), parentId});
        QVERIFY(connection.send(signal));
    };

    // Reuse IDs while omitting default properties and changing toggle/submenu/separator types (#432).
    exporter.layouts[1] = {
        makeItem(10, {{QStringLiteral("label"), QStringLiteral("Open")}}),
        makeItem(11, {{QStringLiteral("label"), QStringLiteral("Wrap")}, {QStringLiteral("toggle-type"), QStringLiteral("checkmark")}}),
        makeItem(12, {{QStringLiteral("label"), QStringLiteral("Recent")}, {QStringLiteral("children-display"), QStringLiteral("submenu")}}),
        makeItem(13, {{QStringLiteral("label"), QStringLiteral("Was separator")}}),
        makeItem(14, {{QStringLiteral("type"), QStringLiteral("separator")}}),
    };
    sendLayoutUpdated(2u, 1);
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().at(0)->text(), QStringLiteral("Open"), 5000);

    const auto refreshed = fileAction->menu()->actions();
    QCOMPARE(refreshed.size(), 5);
    QVERIFY(refreshed.at(0)->isEnabled());
    QVERIFY(refreshed.at(0)->isVisible());
    QVERIFY(refreshed.at(0)->shortcut().isEmpty());
    QVERIFY(refreshed.at(0)->property("_dbusmenu_icon_name").toString().isEmpty());
    QVERIFY(refreshed.at(0)->icon().isNull());

    QVERIFY(refreshed.at(1)->isCheckable());
    QVERIFY(!refreshed.at(1)->isChecked());

    QCOMPARE(refreshed.at(2)->text(), QStringLiteral("Recent"));
    QVERIFY(refreshed.at(2)->menu() != nullptr);

    QCOMPARE(refreshed.at(3)->text(), QStringLiteral("Was separator"));
    QVERIFY(!refreshed.at(3)->isSeparator());

    QVERIFY(refreshed.at(4)->isSeparator());

    // Also verify radio <-> plain toggle-type on the same IDs (#432). An existing
    // folder keeps its submenu when "children-display" disappears, because
    // libdbusmenu-glib drops it whenever a folder becomes empty.
    exporter.layouts[1] = {
        makeItem(11,
                 {{QStringLiteral("label"), QStringLiteral("Mode")},
                  {QStringLiteral("toggle-type"), QStringLiteral("radio")},
                  {QStringLiteral("toggle-state"), 1}}),
        makeItem(12, {{QStringLiteral("label"), QStringLiteral("No submenu")}}),
    };
    sendLayoutUpdated(3u, 1);
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().size(), 2, 5000);
    QVERIFY(fileAction->menu()->actions().at(0)->isCheckable());
    QVERIFY(fileAction->menu()->actions().at(0)->actionGroup() != nullptr);
    QVERIFY(fileAction->menu()->actions().at(0)->isChecked());
    QVERIFY(fileAction->menu()->actions().at(1)->menu() != nullptr);
    QCOMPARE(fileAction->menu()->actions().at(1)->text(), QStringLiteral("No submenu"));

    exporter.layouts[1] = {
        makeItem(11, {{QStringLiteral("label"), QStringLiteral("Mode")}}),
    };
    sendLayoutUpdated(4u, 1);
    QTRY_COMPARE_WITH_TIMEOUT(fileAction->menu()->actions().size(), 1, 5000);
    QVERIFY(!fileAction->menu()->actions().at(0)->isCheckable());
    QVERIFY(fileAction->menu()->actions().at(0)->actionGroup() == nullptr);
}

void AppMenuModelTest::iconSourceRemoval_data()
{
    QTest::addColumn<bool>("layoutRefresh");
    QTest::addColumn<bool>("removeName");
    QTest::addColumn<bool>("kdeTitle");
    QTest::newRow("layout-name") << true << true << false;
    QTest::newRow("layout-data") << true << false << false;
    QTest::newRow("properties-name") << false << true << false;
    QTest::newRow("properties-data") << false << false << false;
    QTest::newRow("properties-title-name") << false << true << true;
}

void AppMenuModelTest::iconSourceRemoval()
{
    QFETCH(bool, layoutRefresh);
    QFETCH(bool, removeName);
    QFETCH(bool, kdeTitle);

    const QString originalTheme = QIcon::themeName();
    const QStringList originalThemePaths = QIcon::themeSearchPaths();
    const auto restoreTheme = qScopeGuard([&] {
        QIcon::setThemeSearchPaths(originalThemePaths);
        QIcon::setThemeName(originalTheme);
    });
    QIcon::setThemeSearchPaths(
        QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("icons"), QStandardPaths::LocateDirectory));
    QIcon::setThemeName(QStringLiteral("breeze"));
    const QString iconName = QStringLiteral("edit-cut");
    const QSize iconSize(22, 22);
    const QImage namedIcon = QIcon::fromTheme(iconName).pixmap(iconSize).toImage().convertToFormat(QImage::Format_ARGB32);
    QVERIFY2(!namedIcon.isNull(), "Breeze must resolve the edit-cut theme icon");

    QImage dataIcon(iconSize, QImage::Format_ARGB32);
    dataIcon.fill(Qt::magenta);
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(dataIcon.save(&buffer, "PNG"));

    const QString exporterConnectionName = QStringLiteral("IconMenuExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(exporterConnectionName);
    });
    auto connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, exporterConnectionName);
    QVERIFY(connection.isConnected());

    const QString iconNameKey = QStringLiteral("icon-name");
    const QString iconDataKey = QStringLiteral("icon-data");
    const QString path = QString::fromLatin1(menuPath);
    FakeMenuObject exporter;
    exporter.includeFile = false;
    exporter.aboutProperties = {{iconNameKey, iconName}, {iconDataKey, png}};
    if (kdeTitle) {
        exporter.aboutProperties.insert(QStringLiteral("x-kde-title"), true);
    }
    QVERIFY(connection.registerVirtualObject(path, &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(path, QDBusConnection::UnregisterNode);
    });

    DBusMenuImporter importer(connection.baseService(), path);
    QTRY_VERIFY(importer.actionForId(2));
    QAction *action = importer.actionForId(2);
    auto *widgetAction = qobject_cast<QWidgetAction *>(action);
    auto *titleWidget = widgetAction ? qobject_cast<QToolButton *>(widgetAction->defaultWidget()) : nullptr;
    QCOMPARE(titleWidget != nullptr, kdeTitle);
    const auto actionIcon = [&] {
        const QIcon icon = titleWidget ? titleWidget->icon() : action->icon();
        return icon.pixmap(iconSize).toImage().convertToFormat(QImage::Format_ARGB32);
    };
    QCOMPARE(actionIcon(), namedIcon);

    const QString removedKey = removeName ? iconNameKey : iconDataKey;
    const QString changedLabel = QStringLiteral("Updated");
    const QString interface = QString::fromLatin1(menuInterface);
    if (layoutRefresh) {
        exporter.aboutProperties.remove(removedKey);
        exporter.aboutLabel = changedLabel;
        auto signal = QDBusMessage::createSignal(path, interface, QStringLiteral("LayoutUpdated"));
        signal.setArguments({1u, 0});
        QVERIFY(connection.send(signal));
    } else {
        const DBusMenuItemList updated{{2, {{QStringLiteral("label"), changedLabel}}}};
        const DBusMenuItemKeysList removed{{2, {removedKey}}};
        auto signal = QDBusMessage::createSignal(path, interface, QStringLiteral("ItemsPropertiesUpdated"));
        signal.setArguments({QVariant::fromValue(updated), QVariant::fromValue(removed)});
        QVERIFY(connection.send(signal));
    }
    QTRY_COMPARE(action->text(), changedLabel);
    QCOMPARE(importer.actionForId(2), action);
    QCOMPARE(actionIcon(), removeName ? dataIcon : namedIcon);
}

void AppMenuModelTest::searchStripsMnemonicsAndKeepsLiteralAmpersands()
{
    DBusMenuTypes_register();

    struct MnemonicMenuExporter final : public QDBusVirtualObject {
        QString introspect(const QString &) const override
        {
            return {};
        }

        bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
        {
            if (message.interface() != QLatin1String(menuInterface)) {
                return false;
            }
            if (message.member() == QLatin1String("GetLayout")) {
                const int parentId = message.arguments().at(0).toInt();
                DBusMenuLayoutItem root;
                root.id = parentId;
                if (parentId == 0) {
                    root.children = {item(1, QStringLiteral("_Edit"), true)};
                } else if (parentId == 1) {
                    root.children = {
                        item(10, QStringLiteral("Cu_t")),
                        item(11, QStringLiteral("P_aste")),
                        item(12, QStringLiteral("_Save & Exit")),
                        item(13, QStringLiteral("Plain")),
                    };
                }
                connection.send(message.createReply({QVariant::fromValue(1u), QVariant::fromValue(root)}));
                return true;
            }
            if (message.member() == QLatin1String("AboutToShow")) {
                connection.send(message.createReply(QVariant(false)));
                return true;
            }
            if (message.member() == QLatin1String("Event")) {
                connection.send(message.createReply());
                return true;
            }
            return false;
        }
    };

    const QString exporterConnectionName = QStringLiteral("MnemonicMenuExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(exporterConnectionName);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, exporterConnectionName);
    QVERIFY(connection.isConnected());

    MnemonicMenuExporter exporter;
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);

    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback(), 5000);
    auto *editAction = model.data(model.index(0, 0), AppMenuModel::ActionRole).value<QAction *>();
    QVERIFY(editAction && editAction->menu());
    QTRY_COMPARE_WITH_TIMEOUT(editAction->menu()->actions().size(), 4, 5000);

    model.initializeSearch();
    auto *searchBar = model.m_searchMenu->findChild<QLineEdit *>();
    QVERIFY(searchBar);

    searchBar->setText(QStringLiteral("Cut"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("Cu&t"));

    searchBar->setText(QStringLiteral("Paste"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("P&aste"));

    searchBar->setText(QStringLiteral("Save & Exit"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("&Save && Exit"));

    searchBar->setText(QStringLiteral("&"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("&Save && Exit"));

    searchBar->setText(QStringLiteral("&&"));
    QCOMPARE(model.m_currentSearchActions.size(), 0);

    searchBar->setText(QStringLiteral("Plain"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("Plain"));

    // Many matches are capped, unchanged match sets do not churn the visible
    // popup, and narrowing still reaches items past the cap (#434).
    for (int i = 0; i < 80; ++i) {
        editAction->menu()->addAction(QStringLiteral("Bulk Command %1").arg(i));
    }
    model.m_searchMenu->popup(QPoint(0, 0));
    QVERIFY(model.m_searchMenu->isVisible());

    int actionEvents = 0;
    struct ActionEventCounter final : QObject {
        int *count = nullptr;
        bool eventFilter(QObject *, QEvent *event) override
        {
            if (event->type() == QEvent::ActionAdded || event->type() == QEvent::ActionRemoved) {
                ++(*count);
            }
            return false;
        }
    } counter;
    counter.count = &actionEvents;
    model.m_searchMenu->installEventFilter(&counter);

    searchBar->setText(QStringLiteral("Bulk"));
    QCOMPARE(model.m_currentSearchActions.size(), 50);
    actionEvents = 0;
    searchBar->setText(QStringLiteral("Bulk Command"));
    QCOMPARE(model.m_currentSearchActions.size(), 50);
    QCOMPARE(actionEvents, 0);

    searchBar->setText(QStringLiteral("Bulk Command 79"));
    QCOMPARE(model.m_currentSearchActions.size(), 1);
    QCOMPARE(model.m_currentSearchActions.constFirst()->text(), QStringLiteral("Bulk Command 79"));

    searchBar->clear();
    QVERIFY(model.m_currentSearchActions.isEmpty());
    model.m_searchMenu->removeEventFilter(&counter);
    model.m_searchMenu->hide();
}

void AppMenuModelTest::destroyedSearchAction()
{
    AppMenuModel model;
    model.initializeSearch();
    auto *searchBar = model.m_searchMenu->findChild<QLineEdit *>();
    QVERIFY(searchBar);
    auto *action = new QAction(QStringLiteral("Transient"));
    model.m_currentSearchActions.append(action);
    delete action;
    // Return and cleanup can race with a submenu's deferred destruction.
    QVERIFY(QMetaObject::invokeMethod(searchBar, "returnPressed"));
    model.removeSearchActionsFromMenu();
    QVERIFY(model.m_currentSearchActions.isEmpty());
}

namespace
{
// Behaves like Firefox through libdbusmenu-glib (#440): opening a folder for
// the first time fills it and renumbers the whole tree, the old ID then fails
// with libdbusmenu's error, and LayoutUpdated(rev, 0) follows.
class FirefoxLikeExporter final : public QDBusVirtualObject
{
public:
    struct Node {
        QString label;
        bool submenu = false;
        bool separator = false;
        QStringList children;
    };

    explicit FirefoxLikeExporter(const QDBusConnection &connection)
        : m_connection(connection)
    {
        add(QStringLiteral("file"), QStringLiteral("_File"), true, {QStringLiteral("newtab"), QStringLiteral("quit")});
        add(QStringLiteral("newtab"), QStringLiteral("New _Tab"));
        add(QStringLiteral("quit"), QStringLiteral("_Quit"));
        add(QStringLiteral("bookmarks"),
            QStringLiteral("_Bookmarks"),
            true,
            {QStringLiteral("showall"), QStringLiteral("sep"), QStringLiteral("work"), QStringLiteral("fun"), QStringLiteral("same1"), QStringLiteral("same2")});
        add(QStringLiteral("showall"), QStringLiteral("Show _All Bookmarks"));
        nodes[QStringLiteral("sep")].separator = true;
        order << QStringLiteral("sep");
        add(QStringLiteral("work"), QStringLiteral("Work"), true, {QStringLiteral("docs"), QStringLiteral("mail"), QStringLiteral("wiki")});
        add(QStringLiteral("fun"), QStringLiteral("Fun"), true, {QStringLiteral("games")});
        add(QStringLiteral("same1"), QStringLiteral("Same"));
        add(QStringLiteral("same2"), QStringLiteral("Same"));
        add(QStringLiteral("docs"), QStringLiteral("Docs"));
        add(QStringLiteral("mail"), QStringLiteral("Mail"));
        add(QStringLiteral("wiki"), QStringLiteral("Wiki"));
        add(QStringLiteral("games"), QStringLiteral("Games"));
        add(QStringLiteral("help"), QStringLiteral("_Help"), true, {QStringLiteral("about")});
        add(QStringLiteral("about"), QStringLiteral("_About"));
        rootChildren = {QStringLiteral("file"), QStringLiteral("bookmarks"), QStringLiteral("help")};
        unfilled = {QStringLiteral("work"), QStringLiteral("fun")};
    }

    QString introspect(const QString &) const override
    {
        return {};
    }

    int idFor(const QString &key) const
    {
        return m_base + int(order.indexOf(key)) + 1;
    }

    QString keyFor(int id) const
    {
        const int index = id - m_base - 1;
        if (index < 0 || index >= order.size() || removed.contains(order.at(index))) {
            return {};
        }
        return order.at(index);
    }

    void renumberAndAnnounce()
    {
        // Like Firefox, new IDs never reuse old ones: jump past the whole tree.
        m_base += 1000 + int(order.size());
        ++m_revision;
        QTimer::singleShot(0, [this] {
            auto signal = QDBusMessage::createSignal(QString::fromLatin1(menuPath), QString::fromLatin1(menuInterface), QStringLiteral("LayoutUpdated"));
            signal.setArguments({QVariant::fromValue(m_revision), 0});
            m_connection.send(signal);
        });
    }

    void resetCounts()
    {
        opened = 0;
        aboutToShow = 0;
        getLayout = 0;
        unknownIdErrors = 0;
    }

    bool handleMessage(const QDBusMessage &message, const QDBusConnection &connection) override
    {
        if (message.interface() != QLatin1String(menuInterface)) {
            return false;
        }
        const int id = message.arguments().at(0).toInt();
        const QString key = id == 0 ? QStringLiteral("root") : keyFor(id);
        if (key.isEmpty() && message.member() != QLatin1String("Event")) {
            ++unknownIdErrors;
            connection.send(message.createErrorReply(QStringLiteral("org.gtk.GDBus.UnmappedGError.Quark._LIBDBUSMENU_2dGLIB.Code0"),
                                                     QStringLiteral("The ID supplied %1 does not refer to a menu item we have").arg(id)));
            return true;
        }
        if (message.member() == QLatin1String("GetLayout")) {
            ++getLayout;
            if (int &failures = failGetLayout[key]; failures != 0) {
                if (failures > 0) {
                    --failures;
                }
                ++getLayoutFailures;
                connection.send(message.createErrorReply(QStringLiteral("org.freedesktop.DBus.Error.Failed"), QStringLiteral("Simulated GetLayout failure")));
                return true;
            }
            DBusMenuLayoutItem root;
            root.id = id;
            if (key == QLatin1String("root") && invalidRootChildren) {
                // Malformed layout: a child with the root's ID 0 and a
                // duplicate unknown ID (#447).
                DBusMenuLayoutItem zero;
                zero.id = 0;
                zero.properties.insert(QStringLiteral("label"), QStringLiteral("Zero"));
                root.children.append(zero);
            }
            const QStringList children = key == QLatin1String("root") ? rootChildren : (unfilled.contains(key) ? QStringList() : nodes.value(key).children);
            for (const QString &child : children) {
                if (removed.contains(child)) {
                    continue;
                }
                const Node node = nodes.value(child);
                DBusMenuLayoutItem item;
                item.id = idFor(child);
                if (node.separator) {
                    item.properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
                } else {
                    item.properties.insert(QStringLiteral("label"), node.label);
                }
                if (node.submenu && !markerless.contains(child)) {
                    item.properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
                }
                root.children.append(item);
            }
            if (invalidRootChildren && key == QLatin1String("root") && !root.children.isEmpty()) {
                root.children.append(root.children.constLast());
            }
            const QDBusMessage reply = message.createReply({QVariant::fromValue(m_revision), QVariant::fromValue(root)});
            if (holdGetLayout.contains(key)) {
                message.setDelayedReply(true);
                heldReplies.append(reply);
            } else if (replyDelayMs > 0) {
                message.setDelayedReply(true);
                QTimer::singleShot(replyDelayMs, [connection, reply] {
                    connection.send(reply);
                });
            } else {
                connection.send(reply);
            }
            return true;
        }
        if (message.member() == QLatin1String("AboutToShow")) {
            ++aboutToShow;
            const auto reply = message.createReply(QVariant(false));
            if (key == holdAboutToShowFor) {
                message.setDelayedReply(true);
                heldAboutToShowReply = reply;
            } else {
                connection.send(reply);
            }
            return true;
        }
        if (message.member() == QLatin1String("Event")) {
            const QString name = message.arguments().at(1).toString();
            events.append({id, name});
            connection.send(message.createReply());
            if (name == QLatin1String("opened")) {
                ++opened;
                if (!key.isEmpty() && addOnOpen.contains(key)) {
                    nodes[key].children.append(addOnOpen.take(key)); // Added on "opened".
                }
                if (!key.isEmpty() && key == fillOnOpen) {
                    unfilled.remove(key); // Filled on "opened" without a renumber.
                }
                if (!key.isEmpty() && key == renumberOnOpen && unfilled.contains(key)) {
                    if (removeOnOpen) {
                        removed.insert(key);
                    } else {
                        if (!renumberKeepsUnfilled) {
                            unfilled.remove(key);
                        }
                        renumberAndAnnounce();
                    }
                }
            }
            return true;
        }
        return false;
    }

    QMap<QString, Node> nodes;
    QStringList order;
    QStringList rootChildren;
    QSet<QString> unfilled;
    QSet<QString> removed;
    // Submenus exported without "children-display", as libdbusmenu-glib does
    // for a folder that became empty.
    QSet<QString> markerless;
    QString renumberOnOpen = QStringLiteral("work");
    QString fillOnOpen;
    QHash<QString, QString> addOnOpen;
    // Remaining simulated GetLayout failures per key; -1 fails every time.
    QHash<QString, int> failGetLayout;
    int getLayoutFailures = 0;
    // GetLayout replies for these keys are held until releaseHeld().
    QSet<QString> holdGetLayout;
    QList<QDBusMessage> heldReplies;
    QString holdAboutToShowFor;
    QDBusMessage heldAboutToShowReply;

    void releaseHeld()
    {
        holdGetLayout.clear();
        for (const QDBusMessage &reply : std::as_const(heldReplies)) {
            m_connection.send(reply);
        }
        heldReplies.clear();
    }
    int replyDelayMs = 0;
    bool invalidRootChildren = false;
    bool renumberKeepsUnfilled = false;
    bool removeOnOpen = false;
    QList<QPair<int, QString>> events;
    int opened = 0;
    int aboutToShow = 0;
    int getLayout = 0;
    int unknownIdErrors = 0;

private:
    void add(const QString &key, const QString &label, bool submenu = false, const QStringList &children = {})
    {
        nodes[key] = {label, submenu, false, children};
        order << key;
    }

public:
    void addNode(const QString &key, const QString &label, bool submenu = false, const QStringList &children = {})
    {
        add(key, label, submenu, children);
    }

    void addFolders(int count)
    {
        for (int i = 0; i < count; ++i) {
            const QString key = QStringLiteral("folder%1").arg(i);
            const QString leaf = QStringLiteral("leaf%1").arg(i);
            add(key, QStringLiteral("Folder %1").arg(i), true, {leaf});
            add(leaf, QStringLiteral("Leaf %1").arg(i));
            nodes[QStringLiteral("bookmarks")].children.append(key);
        }
    }

    void addBookmarks(int count)
    {
        for (int i = 0; i < count; ++i) {
            const QString key = QStringLiteral("extra%1").arg(i);
            add(key, QStringLiteral("Bookmark %1").arg(i));
            nodes[QStringLiteral("bookmarks")].children.append(key);
        }
    }

private:
    QDBusConnection m_connection;
    int m_base = 100;
    quint32 m_revision = 1u;
};

QAction *findPlainAction(QMenu *menu, const QString &label, int skip = 0)
{
    const auto actions = menu->actions();
    for (QAction *action : actions) {
        if (plainLabel(action->text()) == label && skip-- == 0) {
            return action;
        }
    }
    return nullptr;
}

int actionId(const QAction *action)
{
    return action ? action->property("_dbusmenu_id").toInt() : -1;
}
}

void AppMenuModelTest::firefoxRenumberKeepsOpenMenu()
{
    DBusMenuTypes_register();
    const QString name = QStringLiteral("FirefoxLikeExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(name);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
    QVERIFY(connection.isConnected());
    FirefoxLikeExporter exporter(connection);
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);
    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    const auto heading = [&](int row) {
        return model.data(model.index(row, 0), AppMenuModel::ActionRole).value<QAction *>();
    };
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback() && heading(1) && heading(1)->menu() && heading(1)->menu()->actions().size() == 6, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(heading(0)->menu()->actions().size() == 2, 5000);
    const QList<QAction *> headings = {heading(0), heading(1), heading(2)};
    QAction *quit = findPlainAction(heading(0)->menu(), QStringLiteral("Quit"));
    QAction *same1 = findPlainAction(heading(1)->menu(), QStringLiteral("Same"));
    QAction *same2 = findPlainAction(heading(1)->menu(), QStringLiteral("Same"), 1);
    QVERIFY(quit && same1 && same2);

    AppMenuApplet applet(nullptr, KPluginMetaData::fromJsonFile(QStringLiteral(METADATA_FILE)), {});
    applet.setModel(&model);
    QQuickWindow window;
    QQuickItem context(window.contentItem());
    context.setSize(QSizeF(80, 20));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    applet.trigger(&context, 1);
    QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 1);

    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);
    QAction *work = findPlainAction(popup, QStringLiteral("Work"));
    QVERIFY(work && work->menu());
    QPointer<QMenu> folder = work->menu();
    const int oldWorkId = actionId(work);
    // Let the heading's own "opened" and AboutToShow arrive before counting.
    const QPair<int, QString> headingOpened{exporter.idFor(QStringLiteral("bookmarks")), QStringLiteral("opened")};
    QTRY_VERIFY_WITH_TIMEOUT(exporter.events.contains(headingOpened), 5000);
    QTest::qWait(20);
    exporter.resetCounts();

    // The user opens a never-filled folder: Firefox fills it and renumbers.
    QElapsedTimer latency;
    latency.start();
    folder->popup(QPoint(120, 40));
    // Poll every millisecond: QTRY's 50 ms steps would hide the real latency.
    while ((!folder || folder->actions().size() != 3 || !findPlainAction(folder, QStringLiteral("Mail"))) && latency.elapsed() < 5000) {
        QTest::qWait(1);
    }
    QVERIFY(folder && folder->actions().size() == 3 && findPlainAction(folder, QStringLiteral("Mail")));
    qInfo("renumbered folder filled after %.2f ms", latency.nsecsElapsed() / 1e6);
    QVERIFY(folder->isVisible());
    QVERIFY(popup && popup->isVisible());
    QCOMPARE(applet.currentIndex(), 1);
    QCOMPARE(resetSpy.count(), 0);
    QCOMPARE(heading(0), headings.at(0));
    QCOMPARE(heading(1), headings.at(1));
    QCOMPARE(heading(2), headings.at(2));
    QCOMPARE(findPlainAction(popup, QStringLiteral("Work")), work);
    QCOMPARE(actionId(work), exporter.idFor(QStringLiteral("work")));
    QVERIFY(actionId(work) != oldWorkId);
    QCOMPARE(exporter.unknownIdErrors, 1);
    // Only the user's own open; no AboutToShow or "opened" caused by the renumber.
    // The folder's one AboutToShow used the old ID and is the error counted
    // above; none was sent with a new ID.
    QCOMPARE(exporter.opened, 1);
    QCOMPARE(exporter.aboutToShow, 0);

    // The hidden File menu is not fetched for the renumber (#441); its items
    // keep their old IDs until it is searched or opened.
    QTest::qWait(20);
    QVERIFY(actionId(quit) != exporter.idFor(QStringLiteral("quit")));
    model.initializeSearch();
    QVERIFY(model.m_searchBar);
    model.m_searchBar->setText(QStringLiteral("Quit"));
    QTRY_COMPARE_WITH_TIMEOUT(actionId(quit), exporter.idFor(QStringLiteral("quit")), 5000);
    QVERIFY(model.m_currentSearchActions.contains(quit));
    model.m_searchBar->setText(QString());
    QTest::qWait(300); // Let the short eager window after a search expire.

    // Clicks use the current ID, also for duplicate labels, which keep their order.
    QCOMPARE(actionId(same1), exporter.idFor(QStringLiteral("same1")));
    QCOMPARE(actionId(same2), exporter.idFor(QStringLiteral("same2")));
    findPlainAction(folder, QStringLiteral("Mail"))->trigger();
    quit->trigger();
    const QPair<int, QString> mailClick{exporter.idFor(QStringLiteral("mail")), QStringLiteral("clicked")};
    const QPair<int, QString> quitClick{exporter.idFor(QStringLiteral("quit")), QStringLiteral("clicked")};
    QTRY_VERIFY_WITH_TIMEOUT(exporter.events.contains(mailClick) && exporter.events.contains(quitClick), 5000);

    // Ten more renumbers: no resets, no AboutToShow or "opened", and one
    // GetLayout for the root plus each visible submenu (Bookmarks + folder).
    for (int round = 0; round < 10; ++round) {
        exporter.resetCounts();
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(folder, QStringLiteral("Mail"))), exporter.idFor(QStringLiteral("mail")), 5000);
        QTest::qWait(20);
        QCOMPARE(exporter.opened, 0);
        QCOMPARE(exporter.aboutToShow, 0);
        QVERIFY2(exporter.getLayout <= 3, qPrintable(QString::number(exporter.getLayout)));
        QCOMPARE(exporter.unknownIdErrors, 0);
    }
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(popup && popup->isVisible());
    QVERIFY(folder && folder->isVisible());
    QCOMPARE(heading(1), headings.at(1));

    // A reordered visible menu keeps every item object and stays open (#445).
    {
        QList<QPointer<QAction>> before;
        const auto actions = popup->actions();
        for (QAction *action : actions) {
            before.append(action);
        }
        QStringList &children = exporter.nodes[QStringLiteral("bookmarks")].children;
        std::reverse(children.begin(), children.end());
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(popup->actions().constFirst()), exporter.idFor(children.constFirst()), 5000);
        for (const QPointer<QAction> &action : std::as_const(before)) {
            QVERIFY(!action.isNull());
        }
        QVERIFY(popup->isVisible() && folder && folder->isVisible());
        std::reverse(children.begin(), children.end());
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(popup->actions().constFirst()), exporter.idFor(children.constFirst()), 5000);
    }

    // A renumber that drops the open heading's in-flight GetLayout reply must
    // still bring the heading to current IDs (#443).
    exporter.replyDelayMs = 60;
    exporter.renumberAndAnnounce();
    QTest::qWait(30); // the heading's GetLayout is now in flight
    exporter.replyDelayMs = 0;
    exporter.renumberAndAnnounce();
    QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(popup, QStringLiteral("Show All Bookmarks"))), exporter.idFor(QStringLiteral("showall")), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(folder, QStringLiteral("Mail"))), exporter.idFor(QStringLiteral("mail")), 5000);

    // Two renumbers back to back, as at 27.36 s in the Firefox log.
    exporter.renumberAndAnnounce();
    exporter.renumberAndAnnounce();
    QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(folder, QStringLiteral("Mail"))), exporter.idFor(QStringLiteral("mail")), 5000);
    QCOMPARE(actionId(same2), exporter.idFor(QStringLiteral("same2")));
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(popup && popup->isVisible() && folder && folder->isVisible());

    // A rekeyed item that is then removed must leave no dangling entry:
    // a property update for its last ID would touch freed memory (ASan).
    QPointer<QAction> removedSame = same2;
    const int lastSameId = actionId(same2);
    exporter.removed.insert(QStringLiteral("same2"));
    exporter.renumberAndAnnounce();
    QTRY_VERIFY_WITH_TIMEOUT(removedSame.isNull(), 5000);
    {
        const DBusMenuItemList updated{{lastSameId, {{QStringLiteral("label"), QStringLiteral("Gone")}}}};
        auto signal = QDBusMessage::createSignal(QString::fromLatin1(menuPath), QString::fromLatin1(menuInterface), QStringLiteral("ItemsPropertiesUpdated"));
        signal.setArguments({QVariant::fromValue(updated), QVariant::fromValue(DBusMenuItemKeysList{})});
        QVERIFY(connection.send(signal));
    }
    QTRY_COMPARE_WITH_TIMEOUT(actionId(same1), exporter.idFor(QStringLiteral("same1")), 5000);
    QTest::qWait(20);
    QCOMPARE(resetSpy.count(), 0);

    // An empty folder that loses its submenu marker during a renumber keeps
    // its submenu, and opening it shows "(Empty)" and stays open.
    const QPointer<QAction> fun = findPlainAction(popup, QStringLiteral("Fun"));
    QVERIFY(fun && fun->menu());
    exporter.markerless.insert(QStringLiteral("fun"));
    exporter.renumberAndAnnounce();
    QTRY_COMPARE_WITH_TIMEOUT(actionId(fun), exporter.idFor(QStringLiteral("fun")), 5000);
    QVERIFY(fun->menu());
    QCOMPARE(findPlainAction(popup, QStringLiteral("Fun")), fun.data());
    folder->hide();
    QPointer<QMenu> funMenu = fun->menu();
    funMenu->popup(QPoint(140, 60));
    QTRY_VERIFY_WITH_TIMEOUT(funMenu->actions().size() == 1 && funMenu->actions().constFirst()->text() == QStringLiteral("(Empty)"), 5000);
    QVERIFY(!funMenu->actions().constFirst()->isEnabled());
    QTest::qWait(300);
    QVERIFY(funMenu->isVisible());
    // "(Empty)" is owned by its submenu, not by the menu showing it (#446).
    QCOMPARE(funMenu->actions().constFirst()->parent(), funMenu.data());
    QCOMPARE(resetSpy.count(), 0);
    funMenu->hide();
    QTRY_VERIFY(funMenu->isEmpty());

    // A loaded empty folder renumbered while hidden (stale) that the exporter
    // fills on "opened": it is read after "opened", not stuck on "(Empty)" (#444).
    exporter.renumberAndAnnounce();
    QTRY_COMPARE_WITH_TIMEOUT(actionId(fun), exporter.idFor(QStringLiteral("fun")), 5000);
    exporter.markerless.remove(QStringLiteral("fun"));
    exporter.fillOnOpen = QStringLiteral("fun");
    funMenu->popup(QPoint(140, 60));
    QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(funMenu, QStringLiteral("Games")), 5000);
    QVERIFY(!findPlainAction(funMenu, QStringLiteral("(Empty)")));
    funMenu->hide();

    // Opening the stale File heading shows its items at once (no "Loading…")
    // and moves them to current IDs; a click then reaches the exporter.
    QVERIFY(actionId(quit) != exporter.idFor(QStringLiteral("quit")));
    applet.trigger(&context, 0);
    QCOMPARE(applet.currentIndex(), 0);
    QVERIFY(findPlainAction(popup, QStringLiteral("Quit")) == quit);
    QTRY_COMPARE_WITH_TIMEOUT(actionId(quit), exporter.idFor(QStringLiteral("quit")), 5000);
    quit->trigger();
    const QPair<int, QString> staleQuitClick{exporter.idFor(QStringLiteral("quit")), QStringLiteral("clicked")};
    QTRY_VERIFY_WITH_TIMEOUT(exporter.events.contains(staleQuitClick), 5000);
    QCOMPARE(resetSpy.count(), 0);

    // Malformed layouts (child ID 0, duplicate unknown IDs) are ignored (#447).
    exporter.invalidRootChildren = true;
    exporter.renumberAndAnnounce();
    QTRY_COMPARE_WITH_TIMEOUT(actionId(heading(0)), exporter.idFor(QStringLiteral("file")), 5000);
    QTest::qWait(20);
    QCOMPARE(model.rowCount(), 3 + (model.m_searchAction ? 1 : 0));
    for (int row = 0; row < 3; ++row) {
        QVERIFY(actionId(heading(row)) > 0);
    }
    exporter.invalidRootChildren = false;

    // A heading whose label changed is a different item and is recreated.
    folder->hide();
    popup->hide();
    QTRY_COMPARE_WITH_TIMEOUT(applet.currentIndex(), -1, 5000);
    exporter.nodes[QStringLiteral("help")].label = QStringLiteral("_Hilfe");
    exporter.renumberAndAnnounce();
    QTRY_VERIFY_WITH_TIMEOUT(heading(2) && plainLabel(heading(2)->text()) == QStringLiteral("Hilfe"), 5000);
    QVERIFY(heading(2) != headings.at(2));
    QCOMPARE(heading(1), headings.at(1));
}

void AppMenuModelTest::unknownIdWithoutRenumber_data()
{
    QTest::addColumn<bool>("removeOnOpen");
    QTest::newRow("item-removed-no-renumber") << true;
    QTest::newRow("renumbered-folder-still-unfilled") << false;
}

void AppMenuModelTest::unknownIdWithoutRenumber()
{
    QFETCH(bool, removeOnOpen);
    DBusMenuTypes_register();
    const QString name = QStringLiteral("FirefoxLikeRemovalExporter");
    const auto isEmptyPlaceholder = [](QMenu *menu) {
        return menu && menu->actions().size() == 1 && menu->actions().constFirst()->text() == QStringLiteral("(Empty)")
            && !menu->actions().constFirst()->isEnabled();
    };
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(name);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
    QVERIFY(connection.isConnected());
    FirefoxLikeExporter exporter(connection);
    exporter.removeOnOpen = removeOnOpen;
    exporter.renumberKeepsUnfilled = !removeOnOpen;
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);
    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    const auto heading = [&](int row) {
        return model.data(model.index(row, 0), AppMenuModel::ActionRole).value<QAction *>();
    };
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback() && heading(1) && heading(1)->menu() && heading(1)->menu()->actions().size() == 6, 5000);

    QAction *work = findPlainAction(heading(1)->menu(), QStringLiteral("Work"));
    QVERIFY(work && work->menu());
    QPointer<QMenu> folder = work->menu();
    exporter.resetCounts();
    QElapsedTimer elapsed;
    elapsed.start();
    folder->popup(QPoint(120, 40));
    QVERIFY(folder->isVisible());
    if (!removeOnOpen) {
        // Renumbered but still empty: "(Empty)" replaces "Loading…" as soon
        // as the new layout arrives, and the submenu stays open.
        while (!isEmptyPlaceholder(folder) && elapsed.elapsed() < 5000) {
            QTest::qWait(1);
        }
        QVERIFY(isEmptyPlaceholder(folder));
        qInfo("renumbered empty folder showed (Empty) after %lld ms", static_cast<long long>(elapsed.elapsed()));
        QVERIFY(elapsed.elapsed() < 200);
        QTest::qWait(300);
        QVERIFY(folder->isVisible() && isEmptyPlaceholder(folder));
        QCOMPARE(exporter.opened, 1);
        folder->hide();
        QTRY_VERIFY(folder->isEmpty());
        return;
    }
    while (folder && folder->isVisible() && elapsed.elapsed() < 5000) {
        QTest::qWait(1);
    }
    QVERIFY(!folder || !folder->isVisible());
    const qint64 closedAfter = elapsed.elapsed();
    qInfo("empty folder closed after %lld ms", static_cast<long long>(closedAfter));
    if (removeOnOpen) {
        // No renumber came: the 250 ms wait expires, then it closes as before.
        QVERIFY2(closedAfter >= 200 && closedAfter < 2000, qPrintable(QString::number(closedAfter)));
    }
    QCOMPARE(exporter.opened, 1);
    QVERIFY(folder.isNull() || folder->actions().isEmpty());
}

void AppMenuModelTest::renumberEdgeCases_data()
{
    QTest::addColumn<QString>("scenario");
    QTest::newRow("visible-refresh-fails-then-reopen") << QStringLiteral("448");
    QTest::newRow("search-with-failing-stale-menu") << QStringLiteral("449");
    QTest::newRow("search-prefetch-before-opened") << QStringLiteral("450");
    QTest::newRow("same-label-folder-and-command") << QStringLiteral("451");
    QTest::newRow("prefetch-completes-during-open") << QStringLiteral("452");
    QTest::newRow("prefetch-completes-before-open") << QStringLiteral("452-before");
    QTest::newRow("open-search-renumbers-without-typing") << QStringLiteral("453");
    QTest::newRow("reopen-search-after-transient-error") << QStringLiteral("454");
    QTest::newRow("visible-folder-empties-and-loses-marker") << QStringLiteral("455");
    QTest::newRow("unopened-folder-replaced-by-command") << QStringLiteral("456");
}

// Follow-ups for submenu renumbering and Search.
void AppMenuModelTest::renumberEdgeCases()
{
    QFETCH(QString, scenario);
    DBusMenuTypes_register();
    const QString name = QStringLiteral("EdgeCaseExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(name);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
    QVERIFY(connection.isConnected());
    FirefoxLikeExporter exporter(connection);
    if (scenario == QLatin1String("451")) {
        exporter.addNode(QStringLiteral("anchor"), QStringLiteral("Anchor"));
        exporter.addNode(QStringLiteral("workcmd"), QStringLiteral("Work"));
        exporter.nodes[QStringLiteral("bookmarks")].children = {QStringLiteral("work"), QStringLiteral("showall"), QStringLiteral("anchor"), QStringLiteral("workcmd")};
    }
    const bool prefetchBeforeOpen = scenario == QLatin1String("452-before");
    const bool prefetchDuringOpen = scenario == QLatin1String("452");
    if (scenario == QLatin1String("450") || prefetchBeforeOpen || prefetchDuringOpen) {
        exporter.addNode(QStringLiteral("newcmd"), QStringLiteral("New Command"));
    } else if (scenario == QLatin1String("455")) {
        exporter.unfilled.remove(QStringLiteral("fun"));
    } else if (scenario == QLatin1String("456")) {
        exporter.addNode(QStringLiteral("funcmd"), QStringLiteral("Fun"));
    }
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QVERIFY(tasksModel);
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);
    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    const auto heading = [&](int row) {
        return model.data(model.index(row, 0), AppMenuModel::ActionRole).value<QAction *>();
    };
    const int bookmarkCount = exporter.nodes.value(QStringLiteral("bookmarks")).children.size();
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback() && heading(1) && heading(1)->menu() && heading(1)->menu()->actions().size() == bookmarkCount, 5000);
    QTRY_VERIFY_WITH_TIMEOUT(heading(0)->menu()->actions().size() == 2, 5000);
    QAction *quit = findPlainAction(heading(0)->menu(), QStringLiteral("Quit"));
    QVERIFY(quit);

    AppMenuApplet applet(nullptr, KPluginMetaData::fromJsonFile(QStringLiteral(METADATA_FILE)), {});
    applet.setModel(&model);
    QQuickWindow window;
    QQuickItem context(window.contentItem());
    context.setSize(QSizeF(80, 20));
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    const auto settle = [] {
        QTest::qWait(150);
    };

    if (scenario == QLatin1String("448")) {
        // The open heading's refetch after a renumber fails once. Reopening
        // must fetch it again rather than keep dead IDs (#448).
        applet.trigger(&context, 1);
        QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        QAction *showAll = findPlainAction(popup, QStringLiteral("Show All Bookmarks"));
        QVERIFY(showAll);
        settle();
        exporter.failGetLayout[QStringLiteral("bookmarks")] = 1;
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(exporter.getLayoutFailures, 1, 5000);
        settle();
        QVERIFY(actionId(showAll) != exporter.idFor(QStringLiteral("showall")));
        popup->hide();
        QTRY_COMPARE(applet.currentIndex(), -1);
        applet.trigger(&context, 1);
        QTRY_COMPARE_WITH_TIMEOUT(actionId(showAll), exporter.idFor(QStringLiteral("showall")), 5000);
    } else if (scenario == QLatin1String("449")) {
        // A stale menu whose fetch always fails: Search must not loop (#449).
        exporter.failGetLayout[QStringLiteral("file")] = -1;
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(heading(0)), exporter.idFor(QStringLiteral("file")), 5000);
        settle();
        exporter.resetCounts();
        exporter.getLayoutFailures = 0;
        model.initializeSearch();
        applet.trigger(&context, model.rowCount() - 1);
        QVERIFY(QApplication::activePopupWidget());
        model.m_searchBar->setText(QStringLiteral("Qu"));
        QTest::qWait(250);
        model.m_searchBar->setText(QStringLiteral("Qui"));
        QTest::qWait(250);
        QVERIFY2(exporter.getLayoutFailures <= 1, qPrintable(QString::number(exporter.getLayoutFailures)));
        // One fetch per stale heading (File fails, Bookmarks and Help succeed),
        // with no retries of the failing one.
        QVERIFY2(exporter.getLayout <= 3, qPrintable(QString::number(exporter.getLayout)));
        model.m_searchBar->setText(QString());
        // Opening the menu still retries it.
        exporter.failGetLayout[QStringLiteral("file")] = 0;
        applet.trigger(&context, 0);
        QTRY_COMPARE_WITH_TIMEOUT(actionId(quit), exporter.idFor(QStringLiteral("quit")), 5000);
    } else if (scenario == QLatin1String("450") || prefetchBeforeOpen || prefetchDuringOpen) {
        // A Search prefetch taken before "opened" must not stand in for the
        // fetch after it: the item added on "opened" has to appear (#450).
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(heading(0)), exporter.idFor(QStringLiteral("file")), 5000);
        settle();
        model.initializeSearch();
        exporter.holdGetLayout.insert(QStringLiteral("file"));
        Q_EMIT model.m_searchMenu->aboutToShow(); // prefetches the stale File menu
        QTRY_COMPARE_WITH_TIMEOUT(exporter.heldReplies.size(), 1, 5000); // snapshot taken, reply held
        exporter.holdGetLayout.clear(); // later requests answer normally
        exporter.addOnOpen.insert(QStringLiteral("file"), QStringLiteral("newcmd"));
        if (prefetchBeforeOpen) {
            exporter.releaseHeld();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(quit), exporter.idFor(QStringLiteral("quit")), 5000);
        } else if (prefetchDuringOpen) {
            exporter.holdAboutToShowFor = QStringLiteral("file");
        }
        applet.trigger(&context, 0);
        QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        if (prefetchDuringOpen) {
            QTRY_COMPARE_WITH_TIMEOUT(exporter.heldAboutToShowReply.type(), QDBusMessage::ReplyMessage, 5000);
            exporter.releaseHeld();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(quit), exporter.idFor(QStringLiteral("quit")), 5000);
            QVERIFY(!findPlainAction(popup, QStringLiteral("New Command")));
            QVERIFY(connection.send(exporter.heldAboutToShowReply));
        }
        QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(popup, QStringLiteral("New Command")), 5000);
        exporter.releaseHeld(); // the older snapshot arrives and must not remove it
        settle();
        QVERIFY(findPlainAction(popup, QStringLiteral("New Command")));
    } else if (scenario == QLatin1String("453") || scenario == QLatin1String("454")) {
        const bool retry = scenario == QLatin1String("454");
        if (retry) {
            exporter.renumberAndAnnounce();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(heading(0)), exporter.idFor(QStringLiteral("file")), 5000);
            exporter.failGetLayout[QStringLiteral("file")] = 1;
        }
        model.initializeSearch();
        const int searchRow = model.rowCount() - 1;
        applet.trigger(&context, searchRow);
        QPointer<QMenu> search = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(search && search->isVisible());
        if (retry) {
            QTRY_COMPARE_WITH_TIMEOUT(exporter.getLayoutFailures, 1, 5000);
            settle();
            model.m_searchBar->setText(QStringLiteral("Quit"));
            QVERIFY(!findPlainAction(search, QStringLiteral("Quit")));
            search->hide();
            QTRY_COMPARE(applet.currentIndex(), -1);
            applet.trigger(&context, searchRow);
            QVERIFY(search->isVisible());
        } else {
            model.m_searchBar->setText(QStringLiteral("Quit"));
            QCOMPARE(findPlainAction(search, QStringLiteral("Quit")), quit);
            QTest::qWait(300); // beyond the eager window, with Search still open
            exporter.holdGetLayout.insert(QStringLiteral("file"));
            exporter.renumberAndAnnounce();
            QTRY_COMPARE_WITH_TIMEOUT(exporter.heldReplies.size(), 1, 5000);
            QVERIFY(!findPlainAction(search, QStringLiteral("Quit")));
            exporter.releaseHeld();
        }
        QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(search, QStringLiteral("Quit"))), exporter.idFor(QStringLiteral("quit")), 5000);
        auto *result = findPlainAction(search, QStringLiteral("Quit"));
        result->trigger();
        const auto clicked = qMakePair(exporter.idFor(QStringLiteral("quit")), QStringLiteral("clicked"));
        QTRY_VERIFY(exporter.events.contains(clicked));
        if (!retry) {
            search->hide();
            QTRY_COMPARE(applet.currentIndex(), -1);
            QTest::qWait(300);
            exporter.resetCounts();
            exporter.renumberAndAnnounce();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(heading(0)), exporter.idFor(QStringLiteral("file")), 5000);
            settle();
            QCOMPARE(exporter.getLayout, 1); // retained query with Search closed
        }
    } else if (scenario == QLatin1String("455") || scenario == QLatin1String("456")) {
        applet.trigger(&context, 1);
        QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        const QPointer<QAction> oldFolder = findPlainAction(popup, QStringLiteral("Fun"));
        QVERIFY(oldFolder && oldFolder->menu());
        if (scenario == QLatin1String("455")) {
            const QPointer<QMenu> folder = oldFolder->menu();
            folder->popup(QPoint(120, 40));
            QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(folder, QStringLiteral("Games")), 5000);
            exporter.markerless.insert(QStringLiteral("fun"));
            exporter.unfilled.insert(QStringLiteral("fun"));
            exporter.renumberAndAnnounce();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(popup, QStringLiteral("Fun"))), exporter.idFor(QStringLiteral("fun")), 5000);
            QCOMPARE(findPlainAction(popup, QStringLiteral("Fun")), oldFolder.data());
            QVERIFY(folder && folder->isVisible());
            QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(folder, QStringLiteral("(Empty)")), 5000);
        } else {
            QVERIFY(oldFolder->menu()->isEmpty());
            auto &children = exporter.nodes[QStringLiteral("bookmarks")].children;
            std::replace(children.begin(), children.end(), QStringLiteral("fun"), QStringLiteral("funcmd"));
            exporter.removed.insert(QStringLiteral("fun"));
            exporter.renumberAndAnnounce();
            QTRY_COMPARE_WITH_TIMEOUT(actionId(findPlainAction(popup, QStringLiteral("Fun"))), exporter.idFor(QStringLiteral("funcmd")), 5000);
            auto *command = findPlainAction(popup, QStringLiteral("Fun"));
            QVERIFY(command->menu() == nullptr);
            command->trigger();
            const auto clicked = qMakePair(exporter.idFor(QStringLiteral("funcmd")), QStringLiteral("clicked"));
            QTRY_VERIFY(exporter.events.contains(clicked));
        }
    } else {
        // A folder and a command with the same label swap places during a
        // renumber. The command stays a command, the open folder keeps its
        // own ID and submenu (#451).
        applet.trigger(&context, 1);
        QPointer<QMenu> popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        QAction *work = nullptr;
        const auto actions = popup->actions();
        for (QAction *action : actions) {
            if (action->menu() && plainLabel(action->text()) == QStringLiteral("Work")) {
                work = action;
            }
        }
        QVERIFY(work);
        QPointer<QMenu> folder = work->menu();
        folder->popup(QPoint(120, 40));
        QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(folder, QStringLiteral("Mail")), 5000); // fills and renumbers
        settle();
        exporter.nodes[QStringLiteral("bookmarks")].children = {QStringLiteral("showall"), QStringLiteral("anchor"), QStringLiteral("workcmd"), QStringLiteral("work")};
        exporter.renumberAndAnnounce();
        QTRY_COMPARE_WITH_TIMEOUT(actionId(popup->actions().constLast()), exporter.idFor(QStringLiteral("work")), 5000);
        settle();
        QCOMPARE(actionId(work), exporter.idFor(QStringLiteral("work")));
        QCOMPARE(work->menu(), folder.data());
        QVERIFY(folder && folder->isVisible());
        QAction *command = nullptr;
        const auto after = popup->actions();
        for (QAction *action : after) {
            if (actionId(action) == exporter.idFor(QStringLiteral("workcmd"))) {
                command = action;
            }
        }
        QVERIFY(command);
        QVERIFY(command->menu() == nullptr);
    }
}

// Measurement for #440, run only with PLATINUM_MENU_BENCH=1. Environment:
// BENCH_ITEMS extra Bookmarks items, BENCH_REVERSE reverses them on every
// renumber, BENCH_ROUNDS renumbers to time and measure.
void AppMenuModelTest::renumberCost()
{
    if (!qEnvironmentVariableIsSet("PLATINUM_MENU_BENCH")) {
        QSKIP("Set PLATINUM_MENU_BENCH=1 to measure renumber cost");
    }
    const int items = qEnvironmentVariableIntValue("BENCH_ITEMS");
    // BENCH_FOLDERS extra Bookmarks folders, each opened once (loaded) before
    // timing, as after browsing them.
    const int folders = qEnvironmentVariableIntValue("BENCH_FOLDERS");
    const bool reverse = qEnvironmentVariableIntValue("BENCH_REVERSE") != 0;
    const int rounds = qEnvironmentVariableIsSet("BENCH_ROUNDS") ? qEnvironmentVariableIntValue("BENCH_ROUNDS") : 100;
    DBusMenuTypes_register();
    const QString name = QStringLiteral("FirefoxLikeBenchExporter");
    const auto disconnectExporter = qScopeGuard([&] {
        QDBusConnection::disconnectFromBus(name);
    });
    QDBusConnection connection = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
    FirefoxLikeExporter exporter(connection);
    exporter.addFolders(folders);
    exporter.addBookmarks(items);
    exporter.unfilled.remove(QStringLiteral("work"));
    QVERIFY(connection.registerVirtualObject(QString::fromLatin1(menuPath), &exporter, QDBusConnection::SingleNode));
    const auto unregisterExporter = qScopeGuard([&] {
        connection.unregisterObject(QString::fromLatin1(menuPath), QDBusConnection::UnregisterNode);
    });

    AppMenuModel model;
    auto *tasksModel = model.findChild<TaskManager::TasksModel *>();
    QObject::disconnect(tasksModel, nullptr, &model, nullptr);
    tasksModel->blockSignals(true);
    model.updateApplicationMenu(connection.baseService(), QString::fromLatin1(menuPath));
    const auto heading = [&](int row) {
        return model.data(model.index(row, 0), AppMenuModel::ActionRole).value<QAction *>();
    };
    // Headings carry current IDs. Hidden submenus are fetched lazily (#441),
    // so they are not part of the condition.
    const auto current = [&] {
        return actionId(heading(0)) == exporter.idFor(QStringLiteral("file")) && actionId(heading(1)) == exporter.idFor(QStringLiteral("bookmarks"))
            && actionId(heading(2)) == exporter.idFor(QStringLiteral("help")) && heading(1)->menu() && heading(1)->menu()->actions().size() == 6 + folders + items;
    };
    QTRY_VERIFY_WITH_TIMEOUT(!model.usingDesktopFallback() && current(), 10000);
    QAction *work = findPlainAction(heading(1)->menu(), QStringLiteral("Work"));
    work->menu()->popup(QPoint(120, 40));
    QTRY_COMPARE_WITH_TIMEOUT(work->menu()->actions().size(), 3, 5000);
    work->menu()->hide();
    for (int i = 0; i < folders; ++i) {
        QAction *folderAction = findPlainAction(heading(1)->menu(), QStringLiteral("Folder %1").arg(i));
        QVERIFY(folderAction && folderAction->menu());
        folderAction->menu()->popup(QPoint(120, 40));
        // Wait for the real item, not the "Loading…" placeholder.
        QTRY_VERIFY_WITH_TIMEOUT(findPlainAction(folderAction->menu(), QStringLiteral("Leaf %1").arg(i)), 5000);
        folderAction->menu()->hide();
    }
    QSignalSpy resetSpy(&model, &QAbstractItemModel::modelReset);

    const auto countActions = [&] {
        int count = 0;
        const auto menus = QApplication::allWidgets();
        for (QWidget *widget : menus) {
            if (auto *menu = qobject_cast<QMenu *>(widget)) {
                count += menu->actions().size();
            }
        }
        return count;
    };
    int headingReplacements = 0;
    int bookmarkReplacements = 0;
    const auto renumberOnce = [&] {
        const QPointer<QAction> before = heading(1);
        const QPointer<QAction> firstBookmark = before && before->menu() && before->menu()->actions().size() > 6 ? before->menu()->actions().at(6) : nullptr;
        if (reverse) {
            QStringList &children = exporter.nodes[QStringLiteral("bookmarks")].children;
            std::reverse(children.begin() + 6, children.end());
        }
        exporter.renumberAndAnnounce();
        QElapsedTimer guard;
        guard.start();
        while (!current() && guard.elapsed() < 10000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents | QEventLoop::WaitForMoreEvents, 1);
        }
        QTest::qWait(qEnvironmentVariableIsSet("BENCH_SETTLE_MS") ? qEnvironmentVariableIntValue("BENCH_SETTLE_MS") : 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        headingReplacements += heading(1) != before.data() ? 1 : 0;
        if (qEnvironmentVariableIsSet("BENCH_TRACE")) {
            qInfo("TRACE getLayout=%d aboutToShow=%d opened=%d errors=%d current=%d", exporter.getLayout, exporter.aboutToShow, exporter.opened, exporter.unknownIdErrors, int(current()));
        }
        bookmarkReplacements += firstBookmark.isNull() ? 1 : 0;
    };
    for (int i = 0; i < 20; ++i) {
        renumberOnce();
    }
    malloc_trim(0);
    const size_t heapBefore = mallinfo2().uordblks;
    const int actionsBefore = countActions();
    const int widgetsBefore = QApplication::allWidgets().size();
    exporter.resetCounts();
    timespec cpuStart{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpuStart);
    QList<double> wall;
    for (int i = 0; i < rounds; ++i) {
        QElapsedTimer timer;
        timer.start();
        renumberOnce();
        wall << timer.nsecsElapsed() / 1e6;
    }
    timespec cpuEnd{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpuEnd);
    malloc_trim(0);
    std::sort(wall.begin(), wall.end());
    const double cpuMs = (cpuEnd.tv_sec - cpuStart.tv_sec) * 1e3 + (cpuEnd.tv_nsec - cpuStart.tv_nsec) / 1e6;
    qInfo("BENCH items=%d reverse=%d rounds=%d: wall median %.2f ms p95 %.2f ms; main thread CPU %.3f ms per renumber; "
          "heap %+.1f KiB; menu actions %d -> %d; widgets %d -> %d; model resets %lld; heading replaced %d, first bookmark replaced %d; "
          "folders %d, GetLayout %.1f and AboutToShow %.1f per renumber",
          items,
          reverse,
          rounds,
          wall.at(wall.size() / 2),
          wall.at(wall.size() * 95 / 100),
          cpuMs / rounds,
          (double(mallinfo2().uordblks) - double(heapBefore)) / 1024.0,
          actionsBefore,
          countActions(),
          widgetsBefore,
          int(QApplication::allWidgets().size()),
          static_cast<long long>(resetSpy.count()),
          headingReplacements,
          bookmarkReplacements,
          folders,
          double(exporter.getLayout) / rounds,
          double(exporter.aboutToShow) / rounds);
}

QTEST_MAIN(AppMenuModelTest)
#include "appmenumodeltest.moc"
