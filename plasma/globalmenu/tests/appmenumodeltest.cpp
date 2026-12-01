// SPDX-FileCopyrightText: 2026 ChathurangaBW
// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by the Platinum theme on 2026-11-30.

#include "appmenumodel.h"
#include "appmenuapplet.h"
#include <KPluginMetaData>
#include <QApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include "dbusmenutypes_p.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QEvent>
#include <QMenu>
#include <QLineEdit>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QVariant>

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
                    root.children.append(item(2, aboutLabel));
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
    void destroyedSearchAction();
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
    QTRY_COMPARE(applet.currentIndex(), -1); // Truly empty reply.
    QVERIFY(!popup->isVisible());
    QTRY_VERIFY(fakeMenu.hasEvent(1, QStringLiteral("closed")));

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
    QTRY_COMPARE(applet.currentIndex(), -1);
    QVERIFY(!popup->isVisible());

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

QTEST_MAIN(AppMenuModelTest)
#include "appmenumodeltest.moc"
