// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by the Platinum theme on 2026-11-30 and 2026-12-01.
#include "appmenuapplet.h"
#include "appmenumodel.h"

#include <KPluginMetaData>
#include <QApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QtTest>

class MenuModel final : public QAbstractListModel
{
public:
    QMenu root;
    void emitReset()
    {
        beginResetModel();
        endResetModel();
    }
    void removeRowAt(int row)
    {
        if (row < 0 || row >= root.actions().size()) {
            return;
        }
        beginRemoveRows(QModelIndex(), row, row);
        root.removeAction(root.actions().at(row));
        endRemoveRows();
    }
    int rowCount(const QModelIndex &parent = {}) const override
    {
        return parent.isValid() ? 0 : root.actions().size();
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role != AppMenuModel::ActionRole) {
            return {};
        }
        if (!index.isValid()) {
            return QVariant::fromValue(root.menuAction());
        }
        return QVariant::fromValue(root.actions().value(index.row()));
    }
};

class TestApplet final : public AppMenuApplet
{
public:
    TestApplet() : AppMenuApplet(nullptr, KPluginMetaData::fromJsonFile(QStringLiteral(METADATA_FILE)), {}) {}
    using AppMenuApplet::eventFilter;
};

class AppMenuAppletTest final : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void representationsRestoreActions()
    {
        MenuModel model;
        auto *file = model.root.addMenu(QStringLiteral("File"));
        QAction *action = file->addAction(QStringLiteral("Open"));
        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        context.setSize(QSizeF(80, 30));
        for (int i = 0; i < 3; ++i) {
            applet.setView(AppMenuApplet::FullView);
            applet.trigger(&context, 0);
            QCOMPARE(applet.currentIndex(), 0);
            auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(popup);
            QCOMPARE(popup->actions(), QList<QAction *>({action}));
            popup->hide();
            QCOMPARE(file->actions(), QList<QAction *>({action}));
            QCOMPARE(file->menuAction()->menu(), file);
            applet.setView(AppMenuApplet::CompactView);
            applet.trigger(&context, 0);
            QCOMPARE(file->actions(), QList<QAction *>({action}));
            model.root.hide();
        }
        applet.setView(AppMenuApplet::FullView);
        applet.trigger(&context, 0);
        // Changing representation with the popup still open must also restore it.
        applet.setView(AppMenuApplet::CompactView);
        QCOMPARE(file->actions(), QList<QAction *>({action}));
    }

    void navigationNeverExecutesCommands()
    {
        MenuModel model;
        QAction *command = model.root.addAction(QStringLiteral("Command"));
        QSignalSpy triggered(command, &QAction::triggered);
        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        applet.navigate(&context, 0);
        QCOMPARE(triggered.count(), 0);
        applet.trigger(&context, 0);
        QCOMPARE(triggered.count(), 1);
        command->setEnabled(false);
        applet.trigger(&context, 0);
        QCOMPARE(triggered.count(), 1);
        applet.setModel(nullptr);
        applet.trigger(&context, 0);
        applet.navigate(&context, -1);
    }

    void keyboardWrapAndRtl_data()
    {
        QTest::addColumn<bool>("rtl");
        QTest::newRow("ltr") << false;
        QTest::newRow("rtl") << true;
    }
    void keyboardWrapAndRtl()
    {
        QFETCH(bool, rtl);
        QGuiApplication::setLayoutDirection(rtl ? Qt::RightToLeft : Qt::LeftToRight);
        MenuModel model;
        model.root.addMenu(QStringLiteral("First"))->addAction(QStringLiteral("One"));
        model.root.addAction(QStringLiteral("Direct"));
        auto *disabled = model.root.addMenu(QStringLiteral("Disabled"));
        disabled->menuAction()->setEnabled(false);
        auto *hidden = model.root.addMenu(QStringLiteral("Hidden"));
        hidden->menuAction()->setVisible(false);
        model.root.addMenu(QStringLiteral("Last"))->addAction(QStringLiteral("Two"));
        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        applet.trigger(&context, 0);
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup);
        QSignalSpy navigate(&applet, &AppMenuApplet::requestActivateIndex);
        QKeyEvent previous(QEvent::KeyPress, rtl ? Qt::Key_Right : Qt::Key_Left, Qt::NoModifier);
        QVERIFY(applet.eventFilter(popup, &previous));
        QCOMPARE(navigate.takeFirst().at(0).toInt(), 4);
        QKeyEvent next(QEvent::KeyPress, rtl ? Qt::Key_Left : Qt::Key_Right, Qt::NoModifier);
        QVERIFY(applet.eventFilter(popup, &next));
        QCOMPARE(navigate.takeFirst().at(0).toInt(), 4);
        popup->hide();
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
    }

    void sourceCanDisappearWhileOpen()
    {
        MenuModel model;
        auto *file = model.root.addMenu(QStringLiteral("File"));
        file->addAction(QStringLiteral("Open"));
        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        applet.trigger(&context, 0);
        delete file;
        applet.setView(AppMenuApplet::CompactView);
        QCOMPARE(applet.currentIndex(), -1);
    }

    void externalActionMenusReopenAndIgnoreEmptyPopups()
    {
        MenuModel model;
        // DBusMenuImporter creates external QActions owned by the root menu
        // and binds submenus via QAction::setMenu() (#415).
        auto *editAction = new QAction(QStringLiteral("&Edit"), &model.root);
        auto *editMenu = new QMenu(&model.root);
        QAction *undo = editMenu->addAction(QStringLiteral("Undo"));
        QAction *copy = editMenu->addAction(QStringLiteral("Copy"));
        editAction->setMenu(editMenu);
        model.root.addAction(editAction);

        auto *viewAction = new QAction(QStringLiteral("&View"), &model.root);
        auto *viewMenu = new QMenu(&model.root);
        QAction *refresh = viewMenu->addAction(QStringLiteral("Refresh"));
        viewAction->setMenu(viewMenu);
        model.root.addAction(viewAction);

        auto *emptyAction = new QAction(QStringLiteral("&Empty"), &model.root);
        auto *emptyMenu = new QMenu(&model.root);
        emptyAction->setMenu(emptyMenu);
        model.root.addAction(emptyAction);

        QSignalSpy editShowSpy(editMenu, &QMenu::aboutToShow);
        QSignalSpy editHideSpy(editMenu, &QMenu::aboutToHide);
        QSignalSpy viewShowSpy(viewMenu, &QMenu::aboutToShow);

        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        context.setSize(QSizeF(80, 20));

        // Triggering an empty menu from closed must never stick currentIndex (#416).
        applet.trigger(&context, 2);
        QCOMPARE(applet.currentIndex(), -1);
        QCOMPARE(emptyAction->menu(), emptyMenu);

        // Multiple open/close cycles on the same external-QAction menu (#415).
        for (int cycle = 0; cycle < 3; ++cycle) {
            applet.trigger(&context, 0);
            QCOMPARE(applet.currentIndex(), 0);
            auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
            QVERIFY(popup);
            QVERIFY(popup->isVisible());
            QCOMPARE(popup->actions(), QList<QAction *>({undo, copy}));

            popup->hide();
            QCOMPARE(applet.currentIndex(), -1);
            QCOMPARE(editAction->menu(), editMenu);
            QCOMPARE(editMenu->actions(), QList<QAction *>({undo, copy}));
        }
        QCOMPARE(editShowSpy.count(), 3);
        QCOMPARE(editHideSpy.count(), 3);

        // Hover/navigation from Edit (0) -> View (1) -> Empty (2) (#415, #416).
        applet.trigger(&context, 0);
        QCOMPARE(applet.currentIndex(), 0);
        applet.navigate(&context, 1);
        QCOMPARE(applet.currentIndex(), 1);
        QCOMPARE(viewShowSpy.count(), 1);
        QCOMPARE(editHideSpy.count(), 4);
        QCOMPARE(editAction->menu(), editMenu);
        QCOMPARE(editMenu->actions(), QList<QAction *>({undo, copy}));
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup);
        QCOMPARE(popup->actions(), QList<QAction *>({refresh}));

        // Navigating onto an empty menu closes cleanly without phantom-open lockup.
        applet.navigate(&context, 2);
        QCOMPARE(applet.currentIndex(), -1);
        QCOMPARE(viewAction->menu(), viewMenu);
        QCOMPARE(viewMenu->actions(), QList<QAction *>({refresh}));

        // Re-opening Edit immediately afterwards still works.
        applet.trigger(&context, 0);
        QCOMPARE(applet.currentIndex(), 0);
        popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup);
        popup->hide();
        QCOMPARE(applet.currentIndex(), -1);
    }

    void nestedOpenKeepsNewHeading()
    {
        MenuModel model;
        auto *file = model.root.addMenu(QStringLiteral("File"));
        file->addAction(QStringLiteral("Open"));
        auto *edit = model.root.addMenu(QStringLiteral("Edit"));
        auto *copy = edit->addAction(QStringLiteral("Copy"));
        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        QSignalSpy fileShows(file, &QMenu::aboutToShow);
        connect(file, &QMenu::aboutToShow, &applet, [&] {
            applet.trigger(&context, 0);
            applet.trigger(&context, 1);
        });
        applet.trigger(&context, 0);
        QCOMPARE(applet.currentIndex(), 1);
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        QCOMPARE(fileShows.count(), 1);
        QCOMPARE(popup->actions(), QList<QAction *>{copy});
        popup->hide();
        QCOMPARE(edit->actions(), QList<QAction *>{copy});
    }

    void modelResetAndRowRemovalClearPopupState()
    {
        MenuModel model;
        auto *fileAction = new QAction(QStringLiteral("&File"), &model.root);
        auto *fileMenu = new QMenu(&model.root);
        QAction *open = fileMenu->addAction(QStringLiteral("Open"));
        fileAction->setMenu(fileMenu);
        model.root.addAction(fileAction);

        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        context.setSize(QSizeF(80, 20));

        applet.trigger(&context, 0);
        QCOMPARE(applet.currentIndex(), 0);
        model.emitReset();
        QCOMPARE(applet.currentIndex(), -1);
        QCOMPARE(fileAction->menu(), fileMenu);
        QCOMPARE(fileMenu->actions(), QList<QAction *>({open}));

        applet.trigger(&context, 0);
        QCOMPARE(applet.currentIndex(), 0);
        model.removeRowAt(0);
        QCOMPARE(applet.currentIndex(), -1);
        QCOMPARE(fileAction->menu(), fileMenu);
        QCOMPARE(fileMenu->actions(), QList<QAction *>({open}));
    }

    void batchedHeadingSwitchesResizeBothWays()
    {
        MenuModel model;
        auto *longMenu = model.root.addMenu(QStringLiteral("Long"));
        for (int i = 0; i < 30; ++i) {
            longMenu->addAction(QStringLiteral("Extended command label %1").arg(i))->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+A")));
        }
        auto *shortMenu = model.root.addMenu(QStringLiteral("Short"));
        QAction *shortAction = shortMenu->addAction(QStringLiteral("Go"));

        TestApplet applet;
        applet.setModel(&model);
        QQuickWindow window;
        QQuickItem context(window.contentItem());
        context.setSize(QSizeF(80, 20));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        applet.trigger(&context, 0);
        auto *popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        QVERIFY(popup && popup->isVisible());
        QCOMPARE(popup->actions().size(), 30);
        const QSize longSize = popup->size();

        int resizeEvents = 0;
        struct ResizeCounter final : QObject {
            int *count = nullptr;
            bool eventFilter(QObject *, QEvent *event) override
            {
                if (event->type() == QEvent::Resize) {
                    ++(*count);
                }
                return false;
            }
        } counter;
        counter.count = &resizeEvents;
        popup->installEventFilter(&counter);

        // Switching from 30 items down to 1 item must shrink in a single resize (#435).
        applet.navigate(&context, 1);
        QCOMPARE(applet.currentIndex(), 1);
        QVERIFY(popup->isVisible());
        QCOMPARE(popup->actions(), QList<QAction *>({shortAction}));
        QVERIFY(popup->height() < longSize.height());
        QVERIFY(popup->width() < longSize.width());
        QCOMPARE(resizeEvents, 1);

        // Switching back to 30 items must grow back to the full size in a single resize (#435).
        resizeEvents = 0;
        applet.navigate(&context, 0);
        QCOMPARE(applet.currentIndex(), 0);
        QVERIFY(popup->isVisible());
        QCOMPARE(popup->actions().size(), 30);
        QCOMPARE(popup->size(), longSize);
        QCOMPARE(resizeEvents, 1);

        popup->removeEventFilter(&counter);
        popup->hide();
        QCOMPARE(applet.currentIndex(), -1);
    }
};
QTEST_MAIN(AppMenuAppletTest)
#include "appmenuapplettest.moc"
