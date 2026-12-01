#pragma once

#include "systemdata.h"

#include <QFutureWatcher>
#include <QWidget>

class QGridLayout;
class QLabel;
class QShowEvent;
class QTimer;
class QTreeView;

namespace About
{
class ApplicationMemoryModel;

class AboutWindow : public QWidget
{
public:
    explicit AboutWindow(SystemPaths paths);
    ~AboutWindow() override;

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Refresh {
        MachineInfo machine;
        MemorySnapshot memory;
    };

    void refresh();
    void updateSampling();
    void scheduleLayout();
    void updateLayout();
    void updateDisplay();

    const SystemPaths m_paths;
    MemoryCollector m_collector;
    std::optional<MachineInfo> m_machine;
    std::stop_source m_stop;
    QFutureWatcher<Refresh> m_watcher;
    bool m_refreshActive = false;
    bool m_layoutPending = false;
    QTimer *m_timer = nullptr;
    QLabel *m_penguin;
    QGridLayout *m_fields;
    QString m_systemText;
    QString m_swapText;
    QLabel *m_banner;
    QLabel *m_system;
    QLabel *m_total;
    QLabel *m_available;
    QLabel *m_swap;
    QTreeView *m_apps;
    ApplicationMemoryModel *m_model;
};
}
