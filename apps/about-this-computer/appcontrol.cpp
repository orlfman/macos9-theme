#include "appcontrol.h"

#include <QDir>
#include <QDeadlineTimer>
#include <QFile>
#include <QFileInfo>

#include <cerrno>
#include <csignal>
#include <poll.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

using namespace Qt::StringLiterals;

namespace About
{
namespace
{
struct ProcessHandle {
    explicit ProcessHandle(long descriptor) : fd(int(descriptor)) {}
    ~ProcessHandle() { if (fd >= 0) close(fd); }
    ProcessHandle(const ProcessHandle &) = delete;
    ProcessHandle &operator=(const ProcessHandle &) = delete;

    bool alive(int waitMs = 0) const
    {
        pollfd request{fd, POLLIN, 0};
        return fd >= 0 && poll(&request, 1, waitMs) == 0;
    }

    int fd;
};

QByteArray readProc(const QDir &process, const QString &name)
{
    QFile file(process.filePath(name));
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Target {
    explicit Target(int pid) : process(u"/proc/%1"_s.arg(pid)), handle(syscall(SYS_pidfd_open, pid, 0)) {}
    QDir process;
    ProcessHandle handle;
    QString scope;
    QString executable;
    bool windowAnchor = false;

    bool matches(const QByteArray &key, const QByteArray &display) const
    {
        const auto environment = readProc(process, u"environ"_s);
        const auto actualDisplay = graphicalDisplay(key, environment);
        if (!handle.alive() || QFileInfo(process.path()).ownerId() != getuid()
            || (actualDisplay != display && !(windowAnchor && key == "WAYLAND_DISPLAY" && actualDisplay.isEmpty()))) {
            return false;
        }
        if (!scope.isEmpty()) {
            const auto actual = readProc(process, u"cgroup"_s);
            const auto expected = "0::" + scope.toUtf8();
            if (!actual.startsWith(expected + '/') && !actual.startsWith(expected + '\n')) {
                return false;
            }
        }
        return !executable.isEmpty() && QFileInfo(process.filePath(u"exe"_s)).symLinkTarget() == executable
            && handle.alive();
    }
};
}

struct EndTargets {
    QByteArray displayKey;
    QByteArray display;
    std::vector<std::unique_ptr<Target>> processes;
};

QByteArray graphicalDisplay(const QByteArray &key, const QByteArray &environment)
{
    QByteArray display;
    QByteArray runtime;
    for (const auto &entry : environment.split('\0')) {
        if (entry.startsWith(key + '=')) {
            display = entry.mid(key.size() + 1);
        } else if (entry.startsWith("XDG_RUNTIME_DIR=")) {
            runtime = entry.mid(sizeof("XDG_RUNTIME_DIR=") - 1);
        }
    }
    if (key == "WAYLAND_DISPLAY" && !display.isEmpty() && !display.startsWith('/')) {
        return runtime.isEmpty() ? display : runtime + '/' + display;
    }
    return display;
}

std::shared_ptr<const EndTargets> prepareEndTask(const AppMemory &app, const QSet<QString> &windowPids,
                                                const QByteArray &displayKey, const QByteArray &display)
{
    auto result = std::make_shared<EndTargets>();
    result->displayKey = displayKey;
    result->display = display;
    if (display.isEmpty()) {
        return result;
    }

    const auto targetFor = [&](const QString &text) -> std::unique_ptr<Target> {
        const int pid = text.toInt();
        if (pid <= 1 || pid == getpid()) {
            return {};
        }
        auto target = std::make_unique<Target>(pid);
        target->windowAnchor = windowPids.contains(text);
        target->scope = app.scopes.value(text);
        target->executable = QFileInfo(target->process.filePath(u"exe"_s)).symLinkTarget();
        if (target->scope.isEmpty() && normalizedProcessExe(target->executable) != app.controlExecutables.value(text)) {
            return {};
        }
        return target->matches(displayKey, display) ? std::move(target) : nullptr;
    };

    QHash<QString, QSet<QString>> confirmedScopes;
    for (const auto &pid : windowPids) {
        if (app.pids.contains(pid)) {
            if (auto target = targetFor(pid)) {
                if (!target->scope.isEmpty()) {
                    confirmedScopes[target->scope].insert(target->executable);
                }
                result->processes.push_back(std::move(target));
            }
        }
    }
    for (auto it = app.scopes.cbegin(); it != app.scopes.cend(); ++it) {
        if (!windowPids.contains(it.key()) && confirmedScopes.contains(it.value())) {
            // A unit can also contain unrelated binaries launched by an app.
            if (auto target = targetFor(it.key());
                target && confirmedScopes.value(it.value()).contains(target->executable)) {
                result->processes.push_back(std::move(target));
            }
        }
    }
    return result;
}

int endTargetCount(const EndTargets &targets) { return int(targets.processes.size()); }

bool hasEndTargets(const EndTargets &targets)
{
    return !targets.processes.empty();
}

EndResult endTask(const EndTargets &targets)
{
    EndResult result;
    std::vector<const ProcessHandle *> mismatches;
    for (const auto &target : targets.processes) {
        if (!target->handle.alive()) {
            continue;
        }
        if (!target->matches(targets.displayKey, targets.display)) {
            mismatches.push_back(&target->handle);
        } else if (syscall(SYS_pidfd_send_signal, target->handle.fd, SIGKILL, nullptr, 0) == 0) {
            ++result.ended;
        } else if (errno != ESRCH) {
            ++result.failed;
        }
    }
    QDeadlineTimer deadline(250);
    for (const auto *handle : mismatches) {
        result.failed += handle->alive(int(deadline.remainingTime()));
    }
    return result;
}
}
