/*
    SPDX-FileCopyrightText: 2016 Kai Uwe Broulik <kde@privat.broulik.de>
    SPDX-FileCopyrightText: 2016 Chinmoy Ranjan Pradhan <chinmoyrp65@gmail.com>
    SPDX-FileCopyrightText: 2026 ChathurangaBW

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Modified by the Platinum theme on 2026-11-30, 2026-12-01 and 2026-12-02.

#include "appmenumodel.h"
#include "batchmenu.h"
#include "desktopfallback.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusServiceWatcher>
#include <QEvent>
#include <QGuiApplication>
#include <QMenu>
#include <QSet>

#include <KLocalizedString>
#include <QLineEdit>
#include <QListView>
#include <QWidgetAction>
#include <algorithm>

#include <abstracttasksmodel.h>
#include <dbusmenuimporter.h>

namespace
{
constexpr int kMaxSearchResults = 50;

QString stripMnemonics(const QString &text)
{
    if (!text.contains(QLatin1Char('&'))) {
        return text;
    }

    QString plain;
    plain.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (text.at(i) == QLatin1Char('&')) {
            if (i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) {
                plain.append(QLatin1Char('&'));
                ++i;
            }
        } else {
            plain.append(text.at(i));
        }
    }
    return plain;
}
}

class KDBusMenuImporter : public DBusMenuImporter
{
public:
    KDBusMenuImporter(const QString &service, const QString &path)
        : DBusMenuImporter(service, path)
    {
    }

protected:
    QIcon iconForName(const QString &name) override
    {
        return QIcon::fromTheme(name);
    }

    // Imported menus defer relayout during bulk updates (#445).
    QMenu *createMenu(QWidget *parent) override
    {
        return new BatchMenu(parent);
    }

    bool beginMenuChange(QMenu *menu) override
    {
        auto *batch = dynamic_cast<BatchMenu *>(menu);
        if (!batch || batch->isBatching()) {
            return false;
        }
        batch->setBatching(true);
        return true;
    }

    void endMenuChange(QMenu *menu) override
    {
        if (auto *batch = dynamic_cast<BatchMenu *>(menu)) {
            batch->finishBatch();
        }
    }
};

AppMenuModel::AppMenuModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_tasksModel(new TaskManager::TasksModel(this))
    , m_desktopFallback(std::make_unique<DesktopFallback>())
    , m_serviceWatcher(new QDBusServiceWatcher(this))
{
    m_tasksModel->setFilterByScreen(!m_allScreens);
    connect(m_tasksModel, &TaskManager::TasksModel::activeTaskChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel,
            &TaskManager::TasksModel::dataChanged,
            this,
            [this](const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles = QList<int>()) {
                Q_UNUSED(topLeft)
                Q_UNUSED(bottomRight)
                if (roles.contains(TaskManager::AbstractTasksModel::ApplicationMenuObjectPath)
                    || roles.contains(TaskManager::AbstractTasksModel::ApplicationMenuServiceName) || roles.isEmpty()) {
                    onActiveWindowChanged();
                }
                if (roles.contains(TaskManager::AbstractTasksModel::IsWindow)
                    || roles.contains(TaskManager::AbstractTasksModel::IsClosable) || roles.isEmpty()) {
                    updateFallbackWindowActions();
                }
            });
    connect(m_tasksModel, &TaskManager::TasksModel::activityChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::virtualDesktopChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::countChanged, this, &AppMenuModel::onActiveWindowChanged);
    connect(m_tasksModel, &TaskManager::TasksModel::screenGeometryChanged, this, &AppMenuModel::screenGeometryChanged);

    connect(this, &AppMenuModel::modelNeedsUpdate, this, [this] {
        if (!m_updatePending) {
            m_updatePending = true;
            QMetaObject::invokeMethod(this, "update", Qt::QueuedConnection);
        }
    });

    showDesktopFallback();
    onActiveWindowChanged();
    updateFallbackWindowActions();

    m_serviceWatcher->setConnection(QDBusConnection::sessionBus());
    connect(m_serviceWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &serviceName) {
        if (serviceName == m_serviceName) {
            updateApplicationMenu(QString(), QString());
        }
    });

    // Preserve KDE's native Wayland menu-search behavior for real application
    // menus. The desktop fallback itself remains exactly seven top-level menus.
    if (KWindowSystem::isPlatformWayland()) {
        initializeSearch();
    }
}

void AppMenuModel::initializeSearch()
{
    if (!m_searchAction) {
        m_searchAction = new QAction(this);
        m_searchAction->setText(i18n("Search"));
        m_searchAction->setObjectName(QStringLiteral("appmenu"));

        m_searchMenu = std::make_unique<BatchMenu>();
        auto *searchAction = new QWidgetAction(this);
        auto *searchBar = new QLineEdit;
        m_searchBar = searchBar;
        searchBar->setClearButtonEnabled(true);
        searchBar->setPlaceholderText(i18n("Search…"));
        searchBar->setMinimumWidth(200);
        searchBar->setContentsMargins(4, 4, 4, 4);
        searchBar->installEventFilter(this);
        connect(m_tasksModel, &TaskManager::TasksModel::activeTaskChanged, searchBar, [searchBar]() {
            searchBar->setText(QString());
        });
        connect(searchBar, &QLineEdit::textChanged, this, [this](const QString &text) {
            insertSearchActionsIntoMenu(text, true);
        });
        connect(searchBar, &QLineEdit::returnPressed, this, [this]() mutable {
            for (const auto &action : std::as_const(m_currentSearchActions)) {
                if (action && action->isEnabled() && action->isVisible()) {
                    action->trigger();
                    break;
                }
            }
        });
        connect(this, &AppMenuModel::modelNeedsUpdate, searchBar, [this, searchBar]() mutable {
            insertSearchActionsIntoMenu(searchBar->text());
        });
        searchAction->setDefaultWidget(searchBar);
        m_searchMenu->addAction(searchAction);
        m_searchMenu->addSeparator();
        m_searchAction->setMenu(m_searchMenu.get());
        // Fetch stale submenus as soon as Search opens, before the first
        // keystroke, so results carry current IDs (#441).
        connect(m_searchMenu.get(), &QMenu::aboutToShow, this, [this] {
            if (m_importer) {
                m_importer->refreshStaleMenus(true);
            }
        });
    }
}

AppMenuModel::~AppMenuModel() = default;

bool AppMenuModel::menuAvailable() const
{
    return m_menuAvailable;
}

void AppMenuModel::setMenuAvailable(bool set)
{
    if (m_menuAvailable != set) {
        m_menuAvailable = set;
        setVisible(true);
        Q_EMIT menuAvailableChanged();
    }
}

bool AppMenuModel::allScreens() const
{
    return m_allScreens;
}

void AppMenuModel::setallScreens(bool allScreens)
{
    if (m_allScreens == allScreens) {
        return;
    }

    m_allScreens = allScreens;
    m_tasksModel->setFilterByScreen(!m_allScreens);
    Q_EMIT allScreensChanged();
}

bool AppMenuModel::visible() const
{
    return m_visible;
}

void AppMenuModel::setVisible(bool visible)
{
    if (m_visible != visible) {
        m_visible = visible;
        Q_EMIT visibleChanged();
    }
}

QRect AppMenuModel::screenGeometry() const
{
    return m_tasksModel->screenGeometry();
}

void AppMenuModel::setScreenGeometry(QRect geometry)
{
    m_tasksModel->setScreenGeometry(geometry);
}

bool AppMenuModel::usingDesktopFallback() const
{
    return m_desktopFallback && m_menu == m_desktopFallback->menu();
}

int AppMenuModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent)
    if (!m_menuAvailable || !m_menu) {
        return 0;
    }

    const bool includeSearch = m_searchAction && !usingDesktopFallback();
    return m_menu->actions().count() + (includeSearch ? 1 : 0);
}

void AppMenuModel::removeSearchActionsFromMenu()
{
    if (!m_searchAction || !m_searchAction->menu()) {
        m_currentSearchActions.clear();
        return;
    }
    if (m_currentSearchActions.isEmpty()) {
        return;
    }

    QMenu *menu = m_searchAction->menu();
    auto *batchMenu = dynamic_cast<BatchMenu *>(menu);
    if (batchMenu) {
        batchMenu->setBatching(true);
    }
    for (const auto &action : std::as_const(m_currentSearchActions)) {
        if (action) {
            menu->removeAction(action);
        }
    }
    m_currentSearchActions.clear();
    if (batchMenu) {
        batchMenu->finishBatch();
    }
}

void AppMenuModel::insertSearchActionsIntoMenu(const QString &filter, bool queryChanged)
{
    if (!m_searchAction || !m_searchAction->menu() || filter.isEmpty() || usingDesktopFallback()) {
        removeSearchActionsFromMenu();
        return;
    }

    if (m_importer && (queryChanged || m_searchAction->menu()->isVisible())) {
        // Layout changes can invalidate results while the query is unchanged.
        // The importer skips pending and failed requests until the next open.
        m_importer->refreshStaleMenus();
    }
    QList<QAction *> matches;
    matches.reserve(kMaxSearchResults);
    const auto actions = flatActionList();
    for (QAction *action : actions) {
        if (action->isEnabled() && action->isVisible() && !action->isSeparator()
            && stripMnemonics(action->text()).contains(filter, Qt::CaseInsensitive)) {
            matches.append(action);
            if (matches.size() >= kMaxSearchResults) {
                break;
            }
        }
    }

    if (std::ranges::equal(matches, m_currentSearchActions, {}, {}, &QPointer<QAction>::data)) {
        return;
    }

    QMenu *menu = m_searchAction->menu();
    auto *batchMenu = dynamic_cast<BatchMenu *>(menu);
    if (batchMenu) {
        batchMenu->setBatching(true);
    }
    for (const auto &action : std::as_const(m_currentSearchActions)) {
        if (action) {
            menu->removeAction(action);
        }
    }
    m_currentSearchActions.clear();
    m_currentSearchActions.reserve(matches.size());
    for (QAction *action : std::as_const(matches)) {
        menu->addAction(action);
        m_currentSearchActions.append(action);
    }
    if (batchMenu) {
        batchMenu->finishBatch();
    }
}

void AppMenuModel::update()
{
    beginResetModel();
    endResetModel();
    m_updatePending = false;
}

void AppMenuModel::showDesktopFallback()
{
    QMenu *fallback = m_desktopFallback->menu();
    const bool modelChanged = m_menu != fallback;
    m_menu = fallback;
    m_applicationActions.clear();
    setMenuAvailable(true);
    setVisible(true);
    if (modelChanged) {
        Q_EMIT modelNeedsUpdate();
    }
}

void AppMenuModel::onActiveWindowChanged()
{
    // Keep KDE's native rule: panel focus itself must not replace the active
    // application's menu selection.
    if (m_containmentStatus == Plasma::Types::AcceptingInputStatus) {
        return;
    }

    const QModelIndex activeTaskIndex = m_tasksModel->activeTask();
    const QString objectPath = m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::ApplicationMenuObjectPath).toString();
    const QString serviceName = m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::ApplicationMenuServiceName).toString();
    updateApplicationMenu(serviceName, objectPath);
    updateFallbackWindowActions();
}

void AppMenuModel::updateFallbackWindowActions()
{
    const QModelIndex activeTaskIndex = m_tasksModel->activeTask();
    const bool isWindow = activeTaskIndex.isValid()
        && m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::IsWindow).toBool();
    const bool canClose = isWindow
        && m_tasksModel->data(activeTaskIndex, TaskManager::AbstractTasksModel::IsClosable).toBool();

    m_desktopFallback->setActiveWindowActions(
        canClose,
        [this] {
            const QModelIndex activeTask = m_tasksModel->activeTask();
            if (activeTask.isValid()
                && m_tasksModel->data(activeTask, TaskManager::AbstractTasksModel::IsWindow).toBool()
                && m_tasksModel->data(activeTask, TaskManager::AbstractTasksModel::IsClosable).toBool()) {
                m_tasksModel->requestClose(activeTask);
            }
        },
        isWindow,
        [this] {
            QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"),
                                                                   QStringLiteral("/KWin"),
                                                                   QStringLiteral("org.kde.KWin"),
                                                                   QStringLiteral("killWindow"));
            QDBusConnection::sessionBus().asyncCall(message);
        });
}

QHash<int, QByteArray> AppMenuModel::roleNames() const
{
    QHash<int, QByteArray> roleNames;
    roleNames[MenuRole] = QByteArrayLiteral("activeMenu");
    roleNames[ActionRole] = QByteArrayLiteral("activeActions");
    return roleNames;
}

QList<QAction *> AppMenuModel::flatActionList()
{
    QList<QAction *> ret;
    if (!m_menuAvailable || !m_menu) {
        return ret;
    }
    // Follow the currently exported hierarchy. A removed branch may still
    // have live QObjects until deferred deletion runs.
    QSet<QMenu *> visited;
    const auto collect = [&](auto &self, QMenu *menu) -> void {
        if (visited.contains(menu)) {
            return;
        }
        visited.insert(menu);
        const auto actions = menu->actions();
        for (QAction *action : actions) {
            if (QMenu *submenu = action->menu()) {
                if (!m_importer || !m_importer->submenuIsStale(action)) {
                    self(self, submenu);
                }
            } else {
                ret.append(action);
            }
        }
    };
    collect(collect, m_menu);
    return ret;
}

bool AppMenuModel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_searchBar.data() && event->type() == QEvent::Show) {
        m_searchBar->setFocus(Qt::PopupFocusReason);
        m_searchBar->selectAll();
    }
    return QAbstractListModel::eventFilter(watched, event);
}

QVariant AppMenuModel::data(const QModelIndex &index, int role) const
{
    if (!m_menuAvailable || !m_menu) {
        return {};
    }

    if (!index.isValid()) {
        if (role == MenuRole) {
            return QString();
        } else if (role == ActionRole) {
            return QVariant::fromValue(m_menu->menuAction());
        }
    }

    const auto actions = m_menu->actions();
    const int row = index.row();
    const bool includeSearch = m_searchAction && !usingDesktopFallback();
    if (row == actions.count() && includeSearch) {
        if (role == MenuRole) {
            return m_searchAction->text();
        } else if (role == ActionRole) {
            return QVariant::fromValue(m_searchAction.data());
        }
    }
    if (row < 0 || row >= actions.count()) {
        return {};
    }

    if (role == MenuRole) {
        return actions.at(row)->text();
    } else if (role == ActionRole) {
        return QVariant::fromValue(actions.at(row));
    }

    return {};
}

void AppMenuModel::applicationActionChanged()
{
    const int row = m_applicationActions.indexOf(qobject_cast<QAction *>(sender()));
    if (row >= 0) {
        const QModelIndex changed = index(row, 0);
        Q_EMIT dataChanged(changed, changed);
    }
}

void AppMenuModel::updateApplicationActions()
{
    const auto actions = m_menu->actions();
    if (std::ranges::equal(actions, m_applicationActions, {}, {}, &QPointer<QAction>::data)) {
        if (m_searchBar && !m_searchBar->text().isEmpty()) {
            insertSearchActionsIntoMenu(m_searchBar->text());
        }
        return;
    }

    m_applicationActions.clear();
    for (QAction *action : actions) {
        m_applicationActions.append(action);
        if (connect(action, &QAction::changed, this, &AppMenuModel::applicationActionChanged, Qt::UniqueConnection)
            && action->menu()) {
            m_importer->updateMenu(action->menu());
        }
    }
    Q_EMIT modelNeedsUpdate();
}

void AppMenuModel::updateApplicationMenu(const QString &serviceName, const QString &menuObjectPath)
{
    if (m_serviceName == serviceName && m_menuObjectPath == menuObjectPath) {
        if (m_importer && usingDesktopFallback()) {
            QMetaObject::invokeMethod(m_importer.get(), "updateMenu", Qt::QueuedConnection);
        }
        return;
    }

    // Leave no pointer into a menu owned by the previous importer while it is
    // being destroyed. The desktop menu is also what the user should see while
    // a newly focused application's menu is loading.
    showDesktopFallback();
    m_importer.reset();
    removeSearchActionsFromMenu();

    if (serviceName.isEmpty() || menuObjectPath.isEmpty()) {
        m_serviceName.clear();
        m_menuObjectPath.clear();
        m_serviceWatcher->setWatchedServices({});
        return;
    }

    m_serviceName = serviceName;
    m_menuObjectPath = menuObjectPath;
    m_serviceWatcher->setWatchedServices(QStringList({m_serviceName}));

    m_importer = std::make_unique<KDBusMenuImporter>(serviceName, menuObjectPath);
    QMetaObject::invokeMethod(m_importer.get(), "updateMenu", Qt::QueuedConnection);

    connect(m_importer.get(), &DBusMenuImporter::menuUpdated, this, [this](QMenu *menu) {
        if (!m_importer) {
            return;
        }

        QMenu *applicationMenu = m_importer->menu();
        if (!applicationMenu) {
            return;
        }
        if (menu != applicationMenu) {
            if (m_searchBar && !m_searchBar->text().isEmpty()) {
                insertSearchActionsIntoMenu(m_searchBar->text());
            }
            return;
        }

        if (applicationMenu->isEmpty()) {
            // Apps that export an empty menu should behave like the desktop:
            // keep the fallback until a usable menu arrives.
            showDesktopFallback();
            return;
        }

        m_menu = applicationMenu;
        setMenuAvailable(true);
        setVisible(true);
        updateApplicationActions();
    });

    connect(m_importer.get(), &DBusMenuImporter::actionActivationRequested, this, [this](QAction *action) {
        if (!m_menuAvailable || !m_menu || usingDesktopFallback()) {
            return;
        }

        const auto actions = m_menu->actions();
        auto it = std::ranges::find(actions, action);
        if (it != actions.end()) {
            Q_EMIT requestActivateIndex(it - actions.begin());
        }
    });
}

#include "moc_appmenumodel.cpp"
