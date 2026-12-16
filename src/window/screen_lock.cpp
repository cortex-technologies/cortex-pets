#include "window/screen_lock.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QMetaObject>
#include <QString>
#include <QVariant>

namespace pets::window {
namespace {

const QString kService = QStringLiteral("org.freedesktop.ScreenSaver");
const QString kPath = QStringLiteral("/org/freedesktop/ScreenSaver");
const QString kInterface = QStringLiteral("org.freedesktop.ScreenSaver");

}

ScreenLock::ScreenLock(QObject* parent)
    : QObject(parent) {
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        return;
    }
    QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, QStringLiteral("GetActive"));
    QDBusPendingCall pending = bus.asyncCall(call);
    QDBusPendingCallWatcher* watcher = new QDBusPendingCallWatcher(pending, this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher* finished) {
        QDBusMessage reply = finished->reply();
        if (reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()) {
            QVariant value = reply.arguments().front();
            if (value.isValid() && value.canConvert<bool>()) {
                set_locked(value.toBool());
            }
        }
        finished->deleteLater();
    });
    bus.connect(kService, kPath, kInterface, QStringLiteral("ActiveChanged"), this, SLOT(active_changed(bool)));
}

bool ScreenLock::locked() const {
    return locked_;
}

void ScreenLock::set_locked(bool locked) {
    if (locked_ == locked) {
        return;
    }
    locked_ = locked;
    emit changed(locked_);
}

void ScreenLock::active_changed(bool locked) {
    set_locked(locked);
}

}
