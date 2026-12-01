#include "windowtasks.h"
#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/windowtasksmodel.h>

class Plugin final : public QObject, public About::WindowTasks
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.platinum.About.WindowTasks/1")
    Q_INTERFACES(About::WindowTasks)
public:
    Plugin()
    {
        using Roles = TaskManager::AbstractTasksModel;
        appId = Roles::AppId;
        pid = Roles::AppPid;
        closable = Roles::IsClosable;
    }

    QAbstractItemModel *create(QObject *parent) override
    {
        return new TaskManager::WindowTasksModel(parent);
    }

    void closeWindow(QAbstractItemModel *model, const QModelIndex &index) override
    {
        static_cast<TaskManager::WindowTasksModel *>(model)->requestClose(index);
    }
};
#include "windowtasks.moc"
