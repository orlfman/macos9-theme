/* This file is part of the dbusmenu-qt library
    SPDX-FileCopyrightText: 2009 Canonical
    SPDX-FileContributor: Aurelien Gateau <aurelien.gateau@canonical.com>

    Modified by the Platinum theme on 2026-11-30.

    SPDX-License-Identifier: LGPL-2.0-or-later
*/
#include "dbusmenuimporter.h"

#include "debug.h"

#include <KLocalizedString>

#include <QActionGroup>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusVariant>
#include <QDebug>
#include <QFont>
#include <QMenu>
#include <QPointer>
#include <QSet>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QWidgetAction>
#include <utility>

#include "dbusmenushortcut_p.h"
#include "dbusmenutypes_p.h"
#include "utils_p.h"

#include "dbusmenu_interface.h"

#ifdef BENCHMARK
static QTime sChrono;
#endif

#define DMRETURN_IF_FAIL(cond) \
    if (!(cond)) { \
        qCWarning(DBUSMENUQT) << "Condition failed: " #cond; \
        return; \
    }

static constexpr const char *DBUSMENU_PROPERTY_ID = "_dbusmenu_id";
static constexpr const char *DBUSMENU_PROPERTY_ICON_NAME = "_dbusmenu_icon_name";
static constexpr const char *DBUSMENU_PROPERTY_ICON_DATA_HASH = "_dbusmenu_icon_data_hash";

static QAction *createKdeTitle(QAction *action, QWidget *parent)
{
    auto *titleWidget = new QToolButton(nullptr);
    QFont font = titleWidget->font();
    font.setBold(true);
    titleWidget->setFont(font);
    titleWidget->setIcon(action->icon());
    titleWidget->setText(action->text());
    titleWidget->setDown(true);
    titleWidget->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    auto *titleAction = new QWidgetAction(parent);
    titleAction->setDefaultWidget(titleWidget);
    return titleAction;
}

class DBusMenuImporterPrivate
{
public:
    DBusMenuImporter *q;

    DBusMenuInterface *m_interface;
    QMenu *m_menu = nullptr;
    using ActionForId = QMap<int, QAction *>;
    ActionForId m_actionForId;
    // A heading may temporarily present the applet's shared popup. Ownership
    // always follows the original exported submenu.
    QHash<int, QMenu *> m_ownedSubmenus;
    QHash<int, QPointer<QAction>> m_loadingActions;
    struct AppliedLayout {
        quint32 revision = 0;
        quint64 sequence = 0;
    };
    QHash<int, AppliedLayout> m_appliedLayouts;
    quint64 m_layoutRequestSequence = 0;
    QTimer m_pendingLayoutUpdateTimer;

    QSet<int> m_pendingLayoutUpdates;

    static bool isOlderRevision(quint32 incoming, quint32 applied)
    {
        return incoming != applied && static_cast<quint32>(applied - incoming) < 0x80000000u;
    }

    bool isStaleLayout(int id, quint32 revision, quint64 sequence) const
    {
        const auto it = m_appliedLayouts.constFind(id);
        if (it == m_appliedLayouts.constEnd()) {
            return false;
        }
        return isOlderRevision(revision, it->revision) || (revision == it->revision && sequence < it->sequence);
    }

    QDBusPendingCallWatcher *refresh(int id, QPointer<QAction> loading = {})
    {
        const quint64 sequence = ++m_layoutRequestSequence;
        auto call = m_interface->GetLayout(id, 1, QStringList());
        auto *watcher = new QDBusPendingCallWatcher(call, q);
        watcher->setProperty(DBUSMENU_PROPERTY_ID, id);
        QPointer<QAction> heading = m_actionForId.value(id);
        QObject::connect(watcher, &QDBusPendingCallWatcher::finished, q, [this, id, heading, watcher, loading, sequence] {
            if (id == 0 || (heading && m_actionForId.value(id) == heading)) {
                q->slotGetLayoutFinished(watcher, loading, sequence);
            } else {
                watcher->deleteLater();
            }
        });
        return watcher;
    }

    void forgetAction(int id, QAction *action)
    {
        if (m_actionForId.value(id) == action) {
            m_actionForId.remove(id);
            m_ownedSubmenus.remove(id);
            m_loadingActions.remove(id);
            m_appliedLayouts.remove(id);
        }
    }

    void finishLoading(int id, QMenu *menu, QAction *loading)
    {
        if (loading && m_loadingActions.value(id) == loading) {
            m_loadingActions.remove(id);
            menu->removeAction(loading);
            loading->deleteLater();
            if (menu->isEmpty()) {
                menu->hide();
            }
        }
    }

    QMenu *createMenu(QWidget *parent)
    {
        return q->createMenu(parent);
    }

    QAction *createAction(int id, const QVariantMap &_map, QWidget *parent)
    {
        QVariantMap map = _map;
        auto *action = new QAction(parent);
        action->setProperty(DBUSMENU_PROPERTY_ID, id);

        QString type = map.take(QStringLiteral("type")).toString();
        if (type == QLatin1String("separator")) {
            action->setSeparator(true);
        }

        if (map.take(QStringLiteral("children-display")).toString() == QLatin1String("submenu")) {
            QMenu *menu = createMenu(parent);
            action->setMenu(menu);
        }

        QString toggleType = map.take(QStringLiteral("toggle-type")).toString();
        if (!toggleType.isEmpty()) {
            action->setCheckable(true);
            if (toggleType == QLatin1String("radio")) {
                auto *group = new QActionGroup(action);
                group->addAction(action);
            }
        }

        bool isKdeTitle = map.take(QStringLiteral("x-kde-title")).toBool();
        updateAction(action, map, map.keys());

        if (isKdeTitle) {
            QAction *title = createKdeTitle(action, parent);
            title->setProperty(DBUSMENU_PROPERTY_ID, id);
            delete action;
            action = title;
        }

        return action;
    }

    void updateAction(QAction *action, const QVariantMap &map, const QStringList &requestedProperties)
    {
        for (const QString &key : requestedProperties) {
            updateActionProperty(action, key, map.value(key));
        }
    }

    void updateActionProperty(QAction *action, const QString &key, const QVariant &value)
    {
        if (key == QLatin1String("label")) {
            updateActionLabel(action, value);
        } else if (key == QLatin1String("enabled")) {
            updateActionEnabled(action, value);
        } else if (key == QLatin1String("toggle-state")) {
            updateActionChecked(action, value);
        } else if (key == QLatin1String("icon-name")) {
            updateActionIconByName(action, value);
        } else if (key == QLatin1String("icon-data")) {
            updateActionIconByData(action, value);
        } else if (key == QLatin1String("visible")) {
            updateActionVisible(action, value);
        } else if (key == QLatin1String("shortcut")) {
            updateActionShortcut(action, value);
        } else {
            qDebug(DBUSMENUQT) << "Unhandled property update" << key;
        }
    }

    void updateActionLabel(QAction *action, const QVariant &value)
    {
        QString text = swapMnemonicChar(value.toString(), u'_', u'&');
        action->setText(text);
    }

    void updateActionEnabled(QAction *action, const QVariant &value)
    {
        action->setEnabled(value.isValid() ? value.toBool() : true);
    }

    void updateActionChecked(QAction *action, const QVariant &value)
    {
        if (action->isCheckable() && value.isValid()) {
            action->setChecked(value.toInt() == 1);
        }
    }

    void updateActionIconByName(QAction *action, const QVariant &value)
    {
        const QString iconName = value.toString();
        const QString previous = action->property(DBUSMENU_PROPERTY_ICON_NAME).toString();
        if (previous == iconName) {
            return;
        }
        action->setProperty(DBUSMENU_PROPERTY_ICON_NAME, iconName);
        if (iconName.isEmpty()) {
            action->setIcon(QIcon());
            return;
        }
        action->setIcon(q->iconForName(iconName));
    }

    void updateActionIconByData(QAction *action, const QVariant &value)
    {
        const QByteArray data = value.toByteArray();
        uint dataHash = qHash(data);
        uint previousDataHash = action->property(DBUSMENU_PROPERTY_ICON_DATA_HASH).toUInt();
        if (previousDataHash == dataHash) {
            return;
        }
        action->setProperty(DBUSMENU_PROPERTY_ICON_DATA_HASH, dataHash);
        QPixmap pix;
        if (!pix.loadFromData(data)) {
            qDebug(DBUSMENUQT) << "Failed to decode icon-data property for action" << action->text();
            action->setIcon(QIcon());
            return;
        }
        action->setIcon(QIcon(pix));
    }

    void updateActionVisible(QAction *action, const QVariant &value)
    {
        action->setVisible(value.isValid() ? value.toBool() : true);
    }

    void updateActionShortcut(QAction *action, const QVariant &value)
    {
        auto arg = value.value<QDBusArgument>();
        DBusMenuShortcut dmShortcut;
        arg >> dmShortcut;
        QKeySequence keySequence = dmShortcut.toKeySequence();
        action->setShortcut(keySequence);
    }

    QMenu *menuForId(int id) const
    {
        if (id == 0) {
            return q->menu();
        }
        QAction *action = m_actionForId.value(id);
        if (!action) {
            return nullptr;
        }
        return action->menu();
    }

    void slotItemsPropertiesUpdated(const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList);

    void sendEvent(int id, const QString &eventId)
    {
        m_interface->Event(id, eventId, QDBusVariant(QString()), 0u);
    }
};

DBusMenuImporter::DBusMenuImporter(const QString &service, const QString &path, QObject *parent)
    : QObject(parent)
    , d(new DBusMenuImporterPrivate)
{
    DBusMenuTypes_register();

    d->q = this;
    d->m_interface = new DBusMenuInterface(service, path, QDBusConnection::sessionBus(), this);

    d->m_pendingLayoutUpdateTimer.setSingleShot(true);
    connect(&d->m_pendingLayoutUpdateTimer, &QTimer::timeout, this, &DBusMenuImporter::processPendingLayoutUpdates);

    connect(d->m_interface, &DBusMenuInterface::LayoutUpdated, this, &DBusMenuImporter::slotLayoutUpdated);
    connect(d->m_interface, &DBusMenuInterface::ItemActivationRequested, this, &DBusMenuImporter::slotItemActivationRequested);
    connect(d->m_interface,
            &DBusMenuInterface::ItemsPropertiesUpdated,
            this,
            [this](const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList) {
                d->slotItemsPropertiesUpdated(updatedList, removedList);
            });

    d->refresh(0);
}

DBusMenuImporter::~DBusMenuImporter()
{
    if (d->m_menu) {
        d->m_menu->deleteLater();
    }
    delete d;
}

void DBusMenuImporter::slotLayoutUpdated(uint revision, int parentId)
{
    Q_UNUSED(revision)
    // AboutToShow refreshes do not identify the revision of a future signal.
    // Never discard the next LayoutUpdated: it can be a genuine later removal.
    d->m_pendingLayoutUpdates << parentId;
    if (!d->m_pendingLayoutUpdateTimer.isActive()) {
        d->m_pendingLayoutUpdateTimer.start();
    }
}

void DBusMenuImporter::processPendingLayoutUpdates()
{
    const QSet<int> ids = d->m_pendingLayoutUpdates;
    d->m_pendingLayoutUpdates.clear();
    for (int id : ids) {
        // Keep any active Loading placeholder open across intermediate empty
        // LayoutUpdated signals while AboutToShow is still pending (#430);
        // slotGetLayoutFinished clears it immediately once children arrive.
        d->refresh(id);
    }
}

QMenu *DBusMenuImporter::menu() const
{
    if (!d->m_menu) {
        d->m_menu = d->createMenu(nullptr);
        connect(d->m_menu, &QMenu::aboutToShow, this, [this] {
            d->sendEvent(0, QStringLiteral("opened"));
        });
        connect(d->m_menu, &QMenu::aboutToHide, this, &DBusMenuImporter::slotMenuAboutToHide);
    }
    return d->m_menu;
}

void DBusMenuImporterPrivate::slotItemsPropertiesUpdated(const DBusMenuItemList &updatedList, const DBusMenuItemKeysList &removedList)
{
    for (const DBusMenuItem &item : updatedList) {
        QAction *action = m_actionForId.value(item.id);
        if (!action) {
            continue;
        }

        QVariantMap::ConstIterator it = item.properties.constBegin(), end = item.properties.constEnd();
        for (; it != end; ++it) {
            updateActionProperty(action, it.key(), it.value());
        }
    }

    for (const DBusMenuItemKeys &item : removedList) {
        QAction *action = m_actionForId.value(item.id);
        if (!action) {
            continue;
        }

        const auto properties{item.properties};
        for (const QString &key : properties) {
            updateActionProperty(action, key, QVariant());
        }
    }
}

QAction *DBusMenuImporter::actionForId(int id) const
{
    return d->m_actionForId.value(id);
}

void DBusMenuImporter::slotItemActivationRequested(int id, uint /*timestamp*/)
{
    QAction *action = d->m_actionForId.value(id);
    DMRETURN_IF_FAIL(action);
    actionActivationRequested(action);
}

void DBusMenuImporter::slotGetLayoutFinished(QDBusPendingCallWatcher *watcher, QAction *loading, quint64 requestSequence)
{
    int parentId = watcher->property(DBUSMENU_PROPERTY_ID).toInt();
    watcher->deleteLater();

    QMenu *menu = d->menuForId(parentId);

    QDBusPendingReply<uint, DBusMenuLayoutItem> reply = *watcher;
    if (!reply.isValid()) {
        qDebug(DBUSMENUQT) << reply.error().message();
        if (menu) {
            d->finishLoading(parentId, menu, loading);
            Q_EMIT menuUpdated(menu);
        }
        return;
    }

#ifdef BENCHMARK
    qDebug() << "- items received:" << sChrono.elapsed() << "ms";
#endif
    const quint32 revision = reply.argumentAt<0>();
    DBusMenuLayoutItem rootItem = reply.argumentAt<1>();

    if (!menu) {
        qDebug(DBUSMENUQT) << "No menu for id" << parentId;
        return;
    }

    if (d->isStaleLayout(parentId, revision, requestSequence)) {
        // Keep the newer layout intact, while still finishing the active
        // loading request if no newer populated reply already cleared it (#431).
        d->finishLoading(parentId, menu, loading);
        return;
    }

    QSet<int> newDBusMenuItemIds;
    newDBusMenuItemIds.reserve(rootItem.children.count());
    for (const DBusMenuLayoutItem &item : std::as_const(rootItem.children)) {
        newDBusMenuItemIds << item.id;
    }

    QMenu *owner = parentId == 0 ? menu : d->m_ownedSubmenus.value(parentId);
    if (!owner) {
        return;
    }
    d->m_appliedLayouts.insert(parentId, {revision, requestSequence});
    int position = 0;
    for (const DBusMenuLayoutItem &dbusMenuItem : std::as_const(rootItem.children)) {
        DBusMenuImporterPrivate::ActionForId::Iterator it = d->m_actionForId.find(dbusMenuItem.id);
        QAction *action = nullptr;
        if (it == d->m_actionForId.end()) {
            int id = dbusMenuItem.id;
            action = d->createAction(id, dbusMenuItem.properties, owner);
            d->m_actionForId.insert(id, action);

            connect(action, &QObject::destroyed, this, [this, id, action]() {
                d->forgetAction(id, action);
            });

            connect(action, &QAction::triggered, this, [id, this]() {
                actionActivated(id);
            });

            if (QMenu *menuAction = action->menu()) {
                d->m_ownedSubmenus.insert(id, menuAction);
                connect(menuAction, &QMenu::aboutToShow, this, &DBusMenuImporter::slotMenuAboutToShow, Qt::UniqueConnection);
                connect(menuAction, &QMenu::aboutToHide, this, &DBusMenuImporter::slotMenuAboutToHide, Qt::UniqueConnection);
            }
        } else {
            action = *it;
            if (action->parent() != owner) {
                action->setParent(owner);
                if (QMenu *submenu = d->m_ownedSubmenus.value(dbusMenuItem.id)) {
                    submenu->setParent(owner, submenu->windowFlags());
                }
            }
            QStringList filteredKeys = dbusMenuItem.properties.keys();
            filteredKeys.removeOne(QStringLiteral("type"));
            filteredKeys.removeOne(QStringLiteral("toggle-type"));
            filteredKeys.removeOne(QStringLiteral("children-display"));
            d->updateAction(*it, dbusMenuItem.properties, filteredKeys);
        }
        QAction *atPosition = menu->actions().value(position++);
        if (atPosition != action) {
            menu->insertAction(atPosition, action);
        }
    }

    // Remove outdated actions after inserting replacements so reloading a
    // visible QMenu never drops its action count to zero mid-update, while a
    // genuinely emptied menu still becomes empty before menuUpdated() fires.
    const auto currentActions = menu->actions();
    for (QAction *action : currentActions) {
        int id = action->property(DBUSMENU_PROPERTY_ID).toInt();
        if (action != d->m_loadingActions.value(parentId) && !newDBusMenuItemIds.contains(id)) {
            menu->removeAction(action);
            if (action->parent() != owner) {
                continue; // The exporter moved this ID to another branch.
            }
            if (QMenu *owned = d->m_ownedSubmenus.value(id)) {
                const auto descendants = owned->findChildren<QAction *>();
                for (QAction *child : descendants) {
                    d->forgetAction(child->property(DBUSMENU_PROPERTY_ID).toInt(), child);
                }
                owned->deleteLater();
            }
            d->forgetAction(id, action);
            action->deleteLater();
        }
    }

    // A populated layout can arrive ahead of the AboutToShow reply.
    d->finishLoading(parentId, menu, rootItem.children.isEmpty() ? loading : d->m_loadingActions.value(parentId).data());
    Q_EMIT menuUpdated(menu);
}

void DBusMenuImporter::actionActivated(int id)
{
    sendClickedEvent(id);
}

void DBusMenuImporter::sendClickedEvent(int id)
{
    d->sendEvent(id, QStringLiteral("clicked"));
}

void DBusMenuImporter::updateMenu()
{
    updateMenu(DBusMenuImporter::menu());
}

void DBusMenuImporter::updateMenu(QMenu *menu)
{
    requestMenuUpdate(menu, nullptr);
}

void DBusMenuImporter::requestMenuUpdate(QMenu *menu, QAction *loading)
{
    Q_ASSERT(menu);

    QAction *action = menu->menuAction();
    Q_ASSERT(action);

    int id = action->property(DBUSMENU_PROPERTY_ID).toInt();

    auto call = d->m_interface->AboutToShow(id);
    auto *watcher = new QDBusPendingCallWatcher(call, this);
    watcher->setProperty(DBUSMENU_PROPERTY_ID, id);
    QPointer<QAction> heading = d->m_actionForId.value(id);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id, heading, watcher, pending = QPointer(loading)] {
        if (id == 0 || (heading && d->m_actionForId.value(id) == heading)) {
            slotAboutToShowDBusCallFinished(watcher, pending);
        } else {
            watcher->deleteLater();
        }
    });
}

void DBusMenuImporter::slotAboutToShowDBusCallFinished(QDBusPendingCallWatcher *watcher, QAction *loading)
{
    int id = watcher->property(DBUSMENU_PROPERTY_ID).toInt();
    watcher->deleteLater();

    QMenu *menu = d->menuForId(id);
    if (!menu) {
        return;
    }

    QDBusPendingReply<bool> reply = *watcher;
    if (reply.isError()) {
        qDebug(DBUSMENUQT) << "Call to AboutToShow() failed:" << reply.error().message();
        d->finishLoading(id, menu, loading);
        Q_EMIT menuUpdated(menu);
        return;
    }

    bool needRefresh = reply.argumentAt<0>();
    if (needRefresh || menu->isEmpty() || (loading && d->m_loadingActions.value(id) == loading)) {
        d->refresh(id, loading);
    } else {
        Q_EMIT menuUpdated(menu);
    }
}

void DBusMenuImporter::slotMenuAboutToHide()
{
    auto *menu = qobject_cast<QMenu *>(sender());
    Q_ASSERT(menu);

    QAction *action = menu->menuAction();
    Q_ASSERT(action);

    int id = action->property(DBUSMENU_PROPERTY_ID).toInt();
    if (auto loading = d->m_loadingActions.take(id)) {
        menu->removeAction(loading);
        loading->deleteLater();
    }
    d->sendEvent(id, QStringLiteral("closed"));
}

void DBusMenuImporter::slotMenuAboutToShow()
{
    auto *menu = qobject_cast<QMenu *>(sender());
    Q_ASSERT(menu);
    const int id = menu->menuAction()->property(DBUSMENU_PROPERTY_ID).toInt();
    if (menu->isEmpty()) {
        // Keep a dismissible popup for the current input grab while the
        // exporter answers. An empty reply closes it. A late reply after
        // dismissal only updates the source.
        auto *loading = menu->addAction(i18nd("plasma_applet_platinum.globalmenu", "Loading…"));
        loading->setEnabled(false);
        d->m_loadingActions.insert(id, loading);
    }
    d->sendEvent(id, QStringLiteral("opened"));
    requestMenuUpdate(menu, d->m_loadingActions.value(id));
}

QMenu *DBusMenuImporter::createMenu(QWidget *parent)
{
    return new QMenu(parent);
}

QIcon DBusMenuImporter::iconForName(const QString &name)
{
    return QIcon::fromTheme(name);
}

#include "moc_dbusmenuimporter.cpp"
