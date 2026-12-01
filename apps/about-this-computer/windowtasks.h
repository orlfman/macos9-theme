#pragma once
#include <QAbstractItemModel>
#include <QtPlugin>

namespace About
{
struct WindowTasks {
    virtual ~WindowTasks() = default;
    virtual QAbstractItemModel *create(QObject *parent) = 0;
    virtual void closeWindow(QAbstractItemModel *model, const QModelIndex &index) = 0;
    int appId;
    int pid;
    int closable;
};
}
Q_DECLARE_INTERFACE(About::WindowTasks, "org.platinum.About.WindowTasks/1")
