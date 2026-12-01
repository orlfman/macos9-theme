// SPDX-FileCopyrightText: 2026 ChathurangaBW
// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by the Platinum theme on 2026-11-30 and 2026-12-01.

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

    // Also verify radio <-> plain toggle-type and submenu removal on the same IDs (#432).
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
    QVERIFY(fileAction->menu()->actions().at(1)->menu() == nullptr);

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

QTEST_MAIN(AppMenuModelTest)
#include "appmenumodeltest.moc"
