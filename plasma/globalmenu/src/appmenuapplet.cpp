/*
    SPDX-FileCopyrightText: 2016 Kai Uwe Broulik <kde@privat.broulik.de>

    SPDX-License-Identifier: GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL
*/

// Modified by the Platinum theme on 2026-11-30 and 2026-12-01.

#include "appmenuapplet.h"
#include "appmenumodel.h"
#include "batchmenu.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QScreen>
#include <QTimer>
#include <algorithm>

int AppMenuApplet::s_refs = 0;

namespace
{
QPoint boundedMenuPosition(QPoint position, const QSize &size, const QRect &screen)
{
    const int maxX = screen.x() + std::max(0, screen.width() - size.width());
    const int maxY = screen.y() + std::max(0, screen.height() - size.height());
    return {qBound(screen.x(), position.x(), maxX), qBound(screen.y(), position.y(), maxY)};
}

QString viewService()
{
    return QStringLiteral("org.kde.kappmenuview");
}
}

AppMenuApplet::AppMenuApplet(QObject *parent, const KPluginMetaData &data, const QVariantList &args)
    : Plasma::Applet(parent, data, args)
{
    ++s_refs;
    if (s_refs == 1) {
        QDBusConnection::sessionBus().interface()->registerService(viewService(),
                                                                   QDBusConnectionInterface::QueueService,
                                                                   QDBusConnectionInterface::DontAllowReplacement);
    }

    connect(this, &Applet::destroyedChanged, this, [](bool destroyed) {
        if (destroyed) {
            if (--s_refs == 0) {
                QDBusConnection::sessionBus().interface()->unregisterService(viewService());
            }
        } else {
            if (++s_refs == 1) {
                QDBusConnection::sessionBus().interface()->registerService(viewService(),
                                                                           QDBusConnectionInterface::QueueService,
                                                                           QDBusConnectionInterface::DontAllowReplacement);
            }
        }
    });
}

AppMenuApplet::~AppMenuApplet()
{
    if (m_model) {
        disconnect(m_model, nullptr, this, nullptr);
    }
    if (m_currentMenu) {
        m_currentMenu->removeEventFilter(this);
        disconnect(m_currentMenu, nullptr, this, nullptr);
        m_currentMenu->hide();
    }
    restoreSourceMenu();
}

void AppMenuApplet::init()
{
}

QAbstractItemModel *AppMenuApplet::model() const
{
    return m_model;
}

void AppMenuApplet::setModel(QAbstractItemModel *model)
{
    if (m_model != model) {
        if (m_model) {
            disconnect(m_model, nullptr, this, nullptr);
        }
        closeCurrentMenu();
        m_model = model;
        if (m_model) {
            connect(m_model, &QAbstractItemModel::modelAboutToBeReset, this, &AppMenuApplet::closeCurrentMenu);
            connect(m_model, &QAbstractItemModel::rowsAboutToBeRemoved, this, &AppMenuApplet::closeCurrentMenu);
            connect(m_model, &QObject::destroyed, this, &AppMenuApplet::closeCurrentMenu);
        }
        Q_EMIT modelChanged();
    }
}

int AppMenuApplet::view() const
{
    return m_viewType;
}

void AppMenuApplet::setView(int type)
{
    if (m_viewType != type) {
        if (m_currentMenu) {
            m_currentMenu->hide();
            m_currentMenu->removeEventFilter(this);
            disconnect(m_currentMenu, &QMenu::aboutToHide, this, &AppMenuApplet::onMenuAboutToHide);
        }
        restoreSourceMenu();
        m_currentMenu = nullptr;
        m_popupMenu.reset();
        setCurrentIndex(-1);
        m_viewType = type;
        Q_EMIT viewChanged();
    }
}

int AppMenuApplet::currentIndex() const
{
    return m_currentIndex;
}

void AppMenuApplet::setCurrentIndex(int currentIndex)
{
    if (m_currentIndex != currentIndex) {
        m_currentIndex = currentIndex;
        Q_EMIT currentIndexChanged();
    }
}

QQuickItem *AppMenuApplet::buttonGrid() const
{
    return m_buttonGrid;
}

void AppMenuApplet::setButtonGrid(QQuickItem *buttonGrid)
{
    if (m_buttonGrid != buttonGrid) {
        m_buttonGrid = buttonGrid;
        Q_EMIT buttonGridChanged();
    }
}

QAction *AppMenuApplet::actionAt(int idx) const
{
    if (!m_model || idx < 0 || idx >= m_model->rowCount()) {
        return nullptr;
    }

    if (view() == CompactView) {
        return m_model->data(QModelIndex(), AppMenuModel::ActionRole).value<QAction *>();
    }
    if (view() == FullView) {
        const QModelIndex index = m_model->index(idx, 0);
        if (auto *action = m_model->data(index, AppMenuModel::ActionRole).value<QAction *>();
            action && action->isEnabled() && action->isVisible()) {
            return action;
        }
    }
    return nullptr;
}

QMenu *AppMenuApplet::createMenu(int idx) const
{
    QAction *action = actionAt(idx);
    return action ? action->menu() : nullptr;
}

void AppMenuApplet::onMenuAboutToHide()
{
    restoreSourceMenu();
    setCurrentIndex(-1);
}

void AppMenuApplet::restoreSourceMenu()
{
    QPointer<QMenu> source = m_sourceMenu;
    QPointer<QAction> heading = m_sourceAction;
    m_sourceMenu = nullptr;
    m_sourceAction = nullptr;
    if (!m_popupMenu) {
        return;
    }

    auto *batchPopup = static_cast<BatchMenu *>(m_popupMenu.get());
    const bool alreadyBatching = batchPopup->isBatching();
    if (!alreadyBatching) {
        batchPopup->setBatching(true);
    }
    const auto actions = m_popupMenu->actions();
    for (QAction *action : actions) {
        m_popupMenu->removeAction(action);
        if (source) {
            source->addAction(action);
        }
    }
    if (!alreadyBatching) {
        batchPopup->setBatching(false);
    }
    if (heading && source) {
        heading->setMenu(source);
    }
    if (source) {
        Q_EMIT source->aboutToHide();
    }
}

void AppMenuApplet::closeCurrentMenu()
{
    if (m_currentMenu) {
        m_currentMenu->hide();
    }
    restoreSourceMenu();
    setCurrentIndex(-1);
}

void AppMenuApplet::navigate(QQuickItem *ctx, int idx)
{
    // Hover/arrow navigation may open menus, never execute a direct command.
    if (createMenu(idx)) {
        trigger(ctx, idx);
    }
}

Qt::Edges edgeFromLocation(Plasma::Types::Location location)
{
    switch (location) {
    case Plasma::Types::TopEdge:
        return Qt::TopEdge;
    case Plasma::Types::BottomEdge:
        return Qt::BottomEdge;
    case Plasma::Types::LeftEdge:
        return Qt::LeftEdge;
    case Plasma::Types::RightEdge:
        return Qt::RightEdge;
    case Plasma::Types::Floating:
    case Plasma::Types::Desktop:
    case Plasma::Types::FullScreen:
        break;
    }
    return {};
}

void AppMenuApplet::trigger(QQuickItem *ctx, int idx)
{
    if (!m_model || idx < 0 || idx >= m_model->rowCount()) {
        return;
    }
    if (m_currentIndex == idx) {
        if (m_currentMenu && m_currentMenu->isVisible()) {
            return;
        }
        restoreSourceMenu();
        setCurrentIndex(-1);
    }

    if (!ctx || !ctx->window() || !ctx->window()->screen()) {
        return;
    }

    QPointer<QAction> topAction = actionAt(idx);
    QPointer<QMenu> actionMenu = topAction ? topAction->menu() : nullptr;
    if (actionMenu) {
        if (view() == FullView && actionMenu == m_popupMenu.get()) {
            restoreSourceMenu();
            setCurrentIndex(-1);
            return;
        }

        if (view() == FullView) {
            if (m_sourceMenu == actionMenu && m_sourceAction == topAction) {
                return; // This heading is already handling aboutToShow.
            }
            if (!m_popupMenu) {
                m_popupMenu = std::make_unique<BatchMenu>();
                connect(m_popupMenu.get(), &QMenu::aboutToHide, this, &AppMenuApplet::onMenuAboutToHide, Qt::UniqueConnection);
            }
            auto *batchPopup = static_cast<BatchMenu *>(m_popupMenu.get());
            batchPopup->setBatching(true);
            const auto finishPopupBatch = qScopeGuard([guardedPopup = QPointer<BatchMenu>(batchPopup)] {
                if (guardedPopup) {
                    guardedPopup->finishBatch();
                }
            });
            m_currentMenu = m_popupMenu.get();
            restoreSourceMenu();

            m_sourceMenu = actionMenu;
            m_sourceAction = topAction;
            QPointer<AppMenuApplet> self(this);
            Q_EMIT actionMenu->aboutToShow();
            if (!self || m_sourceMenu != actionMenu) {
                return; // Deleted or another trigger took over during aboutToShow.
            }
            if (!topAction || !actionMenu || !topAction->isEnabled() || !topAction->isVisible()) {
                closeCurrentMenu();
                return;
            }
            if (actionMenu->isEmpty()) {
                closeCurrentMenu();
                return;
            }

            const auto sourceActions = m_sourceMenu->actions();
            for (QAction *action : sourceActions) {
                m_sourceMenu->removeAction(action);
                m_currentMenu->addAction(action);
            }
            topAction->setMenu(m_currentMenu);
            batchPopup->setBatching(false);
        } else {
            if (actionMenu->isEmpty()) {
                closeCurrentMenu();
                return;
            }
            m_currentMenu = actionMenu;
        }

        QPointer<QQuickItem> guardedCtx = ctx;
        QTimer::singleShot(0, ctx, [guardedCtx]() {
            if (guardedCtx && guardedCtx->window() && guardedCtx->window()->mouseGrabberItem()) {
                guardedCtx->window()->mouseGrabberItem()->ungrabMouse();
            }
        });

        const auto &geo = ctx->window()->screen()->availableGeometry();
        QPoint pos = ctx->window()->mapToGlobal(ctx->mapToScene(QPointF()).toPoint());

        const Qt::Edges edges = edgeFromLocation(location());
        m_currentMenu->setProperty("_breeze_menu_seamless_edges", QVariant::fromValue(edges));

        if (location() == Plasma::Types::TopEdge) {
            pos.setY(pos.y() + ctx->height());
        }

        m_currentMenu->resize(m_currentMenu->sizeHint());
        pos = boundedMenuPosition(pos, m_currentMenu->size(), geo);

        if (view() == FullView) {
            if (m_currentMenu->isVisible()) {
                m_currentMenu->move(pos);
                m_currentMenu->update();
            } else {
                m_currentMenu->installEventFilter(this);
                m_currentMenu->winId();
                if (m_currentMenu->windowHandle()) {
                    m_currentMenu->windowHandle()->setTransientParent(ctx->window());
                }
                m_currentMenu->popup(pos);
            }
        } else if (view() == CompactView) {
            connect(actionMenu, &QMenu::aboutToHide, this, &AppMenuApplet::onMenuAboutToHide, Qt::UniqueConnection);
            m_currentMenu->popup(pos);
        }

        if (!m_currentMenu || !m_currentMenu->isVisible()) {
            restoreSourceMenu();
            setCurrentIndex(-1);
            return;
        }

        setCurrentIndex(idx);
    } else {
        if (topAction && topAction->isEnabled() && topAction->isVisible()) {
            Q_ASSERT(!topAction->menu());
            topAction->trigger();
        }
    }
}

bool AppMenuApplet::eventFilter(QObject *watched, QEvent *event)
{
    auto *menu = qobject_cast<QMenu *>(watched);
    if (!menu) {
        return false;
    }

    if (menu == m_currentMenu && event->type() == QEvent::Resize && menu->isVisible()) {
        const auto *window = menu->windowHandle();
        const QScreen *screen = window && window->transientParent() ? window->transientParent()->screen() : menu->screen();
        if (screen) {
            const QPoint pos = boundedMenuPosition(menu->pos(), menu->size(), screen->availableGeometry());
            if (pos != menu->pos()) {
                menu->move(pos);
            }
        }
    }

    if (menu == m_currentMenu && event->type() == QEvent::Hide) {
        onMenuAboutToHide();
        return false;
    }

    if (event->type() == QEvent::KeyPress) {
        auto *e = static_cast<QKeyEvent *>(event);

        if (e->key() == Qt::Key_Left || e->key() == Qt::Key_Right) {
            const bool rtl = QGuiApplication::layoutDirection() == Qt::RightToLeft;
            const int forwardKey = rtl ? Qt::Key_Left : Qt::Key_Right;
            if (e->key() == forwardKey && menu->activeAction() && menu->activeAction()->menu()) {
                return false;
            }
            const int count = m_model ? m_model->rowCount() : 0;
            if (count <= 0 || m_currentIndex < 0) {
                return false;
            }
            const int step = e->key() == forwardKey ? 1 : -1;
            for (int distance = 1; distance <= count; ++distance) {
                const int desiredIndex = (m_currentIndex + step * distance + count) % count;
                if (createMenu(desiredIndex)) {
                    Q_EMIT requestActivateIndex(desiredIndex);
                    break;
                }
            }
            return true;
        }
    } else if (event->type() == QEvent::MouseMove) {
        auto *e = static_cast<QMouseEvent *>(event);

        if (!m_buttonGrid || !m_buttonGrid->window()) {
            return false;
        }

        const QPointF &windowLocalPos = m_buttonGrid->window()->mapFromGlobal(e->globalPosition());
        const QPointF &buttonGridLocalPos = m_buttonGrid->mapFromScene(windowLocalPos);
        auto *item = m_buttonGrid->childAt(buttonGridLocalPos.x(), buttonGridLocalPos.y());
        if (!item) {
            return false;
        }

        bool ok;
        const int buttonIndex = item->property("buttonIndex").toInt(&ok);
        if (!ok) {
            return false;
        }

        if (createMenu(buttonIndex)) {
            Q_EMIT requestActivateIndex(buttonIndex);
        }
    }

    return false;
}

K_PLUGIN_CLASS_WITH_JSON(AppMenuApplet, "metadata.json")

#include "appmenuapplet.moc"
#include "moc_appmenuapplet.cpp"
