#include "aboutwindow.h"

#include <KWindowSystem>

#include <QApplication>
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QWindow>

using namespace Qt::StringLiterals;

namespace
{
const auto Service = u"org.platinum.AboutThisComputer"_s;
const auto ObjectPath = u"/AboutThisComputer"_s;

class Activation : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.platinum.AboutThisComputer")

public:
    using QObject::QObject;

Q_SIGNALS:
    void requested(const QString &token);

public Q_SLOTS:
    void Activate(const QString &token) { Q_EMIT requested(token); }
};

QString serviceName()
{
    // A systemd user bus can be shared between graphical sessions.
    auto session = qgetenv("WAYLAND_DISPLAY");
    if (!session.isEmpty()) {
        if (!session.startsWith('/')) {
            session = qgetenv("XDG_RUNTIME_DIR") + '/' + session;
        }
    } else {
        session = qgetenv("DISPLAY");
        if (session.isEmpty()) {
            session = qgetenv("XDG_SESSION_ID");
        }
    }
    const auto hash = QCryptographicHash::hash(session, QCryptographicHash::Sha256).toHex().left(16);
    return Service + u".session_"_s + QString::fromLatin1(hash);
}

QDBusMessage activate(const QDBusConnection &bus, const QString &service, const QString &token)
{
    auto request = QDBusMessage::createMethodCall(service, ObjectPath, Service, u"Activate"_s);
    request << token;
    return bus.call(request, QDBus::Block, 500);
}

bool forwardExisting(char *program, const QString &service, const QString &token)
{
    int argc = 1;
    char *argv[] = {program, nullptr};
    QCoreApplication core(argc, argv);
    const auto connectionName = u"about-startup"_s;
    const auto bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connectionName);
    const auto reply = bus.isConnected() ? bus.interface()->isServiceRegistered(service) : QDBusReply<bool>();
    const bool delivered = reply.isValid() && reply.value()
        && activate(bus, service, token).type() == QDBusMessage::ReplyMessage;
    QDBusConnection::disconnectFromBus(connectionName);
    return delivered;
}
}

int main(int argc, char *argv[])
{
    const auto activationToken = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
    const auto service = serviceName();
    char fallbackProgram[] = "about-this-computer";
    char *program = (argc > 0 && argv && argv[0]) ? argv[0] : fallbackProgram;
    if (forwardExisting(program, service, activationToken)) {
        return 0;
    }
    QApplication app(argc, argv);
    QApplication::setApplicationName(u"about-this-computer"_s);
    QApplication::setApplicationDisplayName(QObject::tr("About This Computer"));
    QApplication::setDesktopFileName(u"platinum.about"_s);

    Activation activation;
    auto bus = QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.registerObject(ObjectPath, &activation, QDBusConnection::ExportAllSlots)
        && !bus.registerService(service)) {
        const auto reply = activate(bus, service, activationToken);
        if (reply.type() == QDBusMessage::ReplyMessage) {
            return 0;
        }
        // The first process can exit while a second launch is on its way.
        if (!bus.registerService(service)) {
            qWarning("Could not activate About This Computer: %s", qPrintable(reply.errorMessage()));
            return 1;
        }
    }

    About::AboutWindow window(About::systemPaths());
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &activation, [&] {
        if (bus.isConnected()) {
            bus.unregisterService(service);
            bus.unregisterObject(ObjectPath);
        }
    });
    QObject::connect(&activation, &Activation::requested, &window, [&](const QString &token) {
        if (window.isMinimized()) {
            window.setWindowState(window.windowState() & ~Qt::WindowMinimized);
        }
        window.show();
        if (!KWindowSystem::isPlatformWayland()) {
            window.raise();
            window.activateWindow();
        } else if (!token.isEmpty()) {
            if (auto *handle = window.windowHandle()) {
                KWindowSystem::setCurrentXdgActivationToken(token);
                KWindowSystem::activateWindow(handle);
            }
        }
    });
    window.show();
    return app.exec();
}

#include "main.moc"
