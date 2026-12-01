#pragma once

#include "systemdata.h"

#include <QList>

#include <memory>

namespace About
{
struct EndTargets;
struct EndResult {
    int ended = 0;
    int failed = 0;
};

QByteArray graphicalDisplay(const QByteArray &key, const QByteArray &environment);

// Model PIDs only anchor the targets. The worker independently verifies the
// desktop entry's scope or executable and the graphical session.
std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const QSet<QString> &windowPids,
                                                const QByteArray &displayKey, const QByteArray &display);
int endTargetCount(const EndTargets &targets);
bool hasEndTargets(const EndTargets &targets);
EndResult endTask(const EndTargets &targets);
}
