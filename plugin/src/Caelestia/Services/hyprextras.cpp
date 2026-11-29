#include "hyprextras.hpp"

#include <qdir.h>
#include <qjsonarray.h>
#include <qlocalsocket.h>
#include <qloggingcategory.h>
#include <qset.h>
#include <qvariant.h>

#include "hyprdevices.hpp"

namespace {

Q_LOGGING_CATEGORY(lcHypr, "caelestia.services.hypr", QtInfoMsg)

} // namespace

namespace caelestia::shell::services::hypr {

using Qt::StringLiterals::operator""_s;

HyprExtras::HyprExtras(QObject* parent)
    : QObject(parent)
    , m_socket(nullptr)
    , m_socketValid(false)
    , m_devices(new HyprDevices(this)) {
    const auto his = qEnvironmentVariable("HYPRLAND_INSTANCE_SIGNATURE");
    if (his.isEmpty()) {
        qCWarning(lcHypr) << "$HYPRLAND_INSTANCE_SIGNATURE is unset. Unable to connect to Hyprland socket.";
        return;
    }

    auto hyprDir = u"%1/hypr/%2"_s.arg(qEnvironmentVariable("XDG_RUNTIME_DIR"), his);
    if (!QDir(hyprDir).exists()) {
        hyprDir = u"/tmp/hypr/"_s + his;

        if (!QDir(hyprDir).exists()) {
            qCWarning(lcHypr) << "Hyprland socket directory does not exist. Unable to connect to Hyprland socket.";
            return;
        }
    }

    m_requestSocket = hyprDir + u"/.socket.sock"_s;

    refreshOptions();
    refreshDevices();

    m_socket = new QLocalSocket(this);

    QObject::connect(m_socket, &QLocalSocket::errorOccurred, this, &HyprExtras::socketError);
    QObject::connect(m_socket, &QLocalSocket::stateChanged, this, &HyprExtras::socketStateChanged);
    QObject::connect(m_socket, &QLocalSocket::readyRead, this, &HyprExtras::readEvent);

    m_socket->connectToServer(hyprDir + u"/.socket2.sock"_s, QLocalSocket::ReadOnly);
}

QVariantHash HyprExtras::options() const {
    return m_options;
}

QVariantMap HyprExtras::activeWindow() const {
    return m_activeWindow;
}

HyprDevices* HyprExtras::devices() const {
    return m_devices;
}

void HyprExtras::message(const QString& message) {
    if (message.isEmpty()) {
        return;
    }

    makeRequest(message, [](bool success, const QByteArray& res) {
        if (!success) {
            qCWarning(lcHypr) << "message: request error:" << QString::fromUtf8(res);
        }
    });
}

void HyprExtras::batchMessage(const QStringList& messages) {
    if (messages.isEmpty()) {
        return;
    }

    makeRequest(u"[[BATCH]]"_s + messages.join(u";"_s), [](bool success, const QByteArray& res) {
        if (!success) {
            qCWarning(lcHypr) << "batchMessage: request error:" << QString::fromUtf8(res);
        }
    });
}

void HyprExtras::applyOptions(const QVariantHash& options) {
    if (options.isEmpty()) {
        return;
    }

    QString request;
    request.reserve(12 + options.size() * 40);
    request += u"[[BATCH]]"_s;
    for (auto it = options.constBegin(); it != options.constEnd(); ++it) {
        if (!m_usingLua) {
            request += u"keyword "_s + it.key() + u' ' + it.value().toString() + u';';
        } else {
            const auto parts = it.key().split(u':');
            request += u"eval hl.config({ "_s + parts.join(u" = { "_s) + u" = "_s + it.value().toString() +
                       u" }"_s.repeated(parts.size() - 1) + u" });"_s;
        }
    }

    makeRequest(request, [this](bool success, const QByteArray& res) {
        if (success) {
            refreshOptions();
        } else {
            qCWarning(lcHypr) << "applyOptions: request error" << QString::fromUtf8(res);
        }
    });
}

void HyprExtras::refreshOptions() {
    if (!m_optionsRefresh.isNull()) {
        m_optionsRefresh->close();
    }

    m_optionsRefresh = makeRequestJson(u"descriptions"_s, [this](bool success, const QJsonDocument& response) {
        m_optionsRefresh.reset();
        if (!success) {
            return;
        }

        const auto options = response.array();
        bool dirty = false;

        for (const auto& o : std::as_const(options)) {
            const auto obj = o.toObject();
            const auto key = obj.value(u"value"_s).toString();
            const auto value = obj.value(u"data"_s).toObject().value(u"current"_s).toVariant();
            if (m_options.value(key) != value) {
                dirty = true;
                m_options.insert(key, value);
            }
        }

        if (dirty) {
            emit optionsChanged();
        }
    });
}

void HyprExtras::refreshDevices() {
    if (!m_devicesRefresh.isNull()) {
        m_devicesRefresh->close();
    }

    m_devicesRefresh = makeRequestJson(u"devices"_s, [this](bool success, const QJsonDocument& response) {
        m_devicesRefresh.reset();
        if (success) {
            m_devices->updateLastIpcObject(response.object());
        }
    });
}

void HyprExtras::refreshActiveWindow() {
    if (!m_activeWindowRefresh.isNull()) {
        m_activeWindowPending = true;
        return;
    }

    m_activeWindowPending = false;
    m_activeWindowRefresh = makeRequest(u"j/activewindow"_s, [this](bool success, const QByteArray& raw) {
        m_activeWindowRefresh.reset();
        if (success && raw != m_lastActiveWindowRaw) {
            m_lastActiveWindowRaw = raw;
            QJsonParseError err{};
            const auto response = QJsonDocument::fromJson(raw, &err);
            if (err.error == QJsonParseError::NoError && response.isObject()) {
                const auto obj = response.object();
                const auto at = obj.value(u"at"_s).toArray();
                const auto size = obj.value(u"size"_s).toArray();
                QVariantMap next;
                if (at.size() == 2 && size.size() == 2 && !obj.value(u"address"_s).toString().isEmpty()) {
                    next.insert(u"address"_s, obj.value(u"address"_s).toString());
                    next.insert(u"monitor"_s, obj.value(u"monitor"_s).toInt(-1));
                    next.insert(u"fullscreen"_s, obj.value(u"fullscreen"_s).toInt(0));
                    next.insert(u"mapped"_s, obj.value(u"mapped"_s).toBool(true));
                    next.insert(u"workspace"_s, obj.value(u"workspace"_s).toObject().value(u"name"_s).toString());
                    next.insert(u"x"_s, at.at(0).toDouble());
                    next.insert(u"y"_s, at.at(1).toDouble());
                    next.insert(u"width"_s, size.at(0).toDouble());
                    next.insert(u"height"_s, size.at(1).toDouble());
                }

                if (m_activeWindow != next) {
                    m_activeWindow = std::move(next);
                    emit activeWindowChanged();
                }
            }
        }

        if (m_activeWindowPending) {
            m_activeWindowPending = false;
            refreshActiveWindow();
        }
    });
}

void HyprExtras::socketError(QLocalSocket::LocalSocketError error) const {
    if (!m_socketValid) {
        qCWarning(lcHypr) << "socketError: unable to connect to Hyprland event socket:" << error;
    } else {
        qCWarning(lcHypr) << "socketError: Hyprland event socket error:" << error;
    }
}

void HyprExtras::socketStateChanged(QLocalSocket::LocalSocketState state) {
    if (state == QLocalSocket::UnconnectedState && m_socketValid) {
        qCWarning(lcHypr) << "socketStateChanged: Hyprland event socket disconnected.";
    }

    m_socketValid = state == QLocalSocket::ConnectedState;
}

void HyprExtras::readEvent() {
    while (true) {
        auto rawEvent = m_socket->readLine();
        if (rawEvent.isEmpty()) {
            break;
        }
        rawEvent.truncate(rawEvent.length() - 1); // Remove trailing \n
        const auto sep = rawEvent.indexOf(">>");
        if (sep < 0) {
            qCWarning(lcHypr) << "readEvent: malformed event (no >> separator):" << rawEvent;
            continue;
        }
        handleEvent(QString::fromUtf8(QByteArrayView(rawEvent.data(), sep)));
    }
}

void HyprExtras::handleEvent(const QString& event) {
    static const QSet<QString> kActiveWindowEvents = {
        u"activewindowv2"_s,
        u"openwindow"_s,
        u"closewindow"_s,
        u"movewindow"_s,
        u"movewindowv2"_s,
        u"fullscreen"_s,
        u"changefloatingmode"_s,
        u"workspace"_s,
        u"workspacev2"_s,
        u"activespecial"_s,
        u"focusedmon"_s,
        u"focusedmonv2"_s,
    };
    if (event == u"configreloaded"_s) {
        refreshOptions();
    } else if (event == u"activelayout"_s) {
        refreshDevices();
    } else if (kActiveWindowEvents.contains(event)) {
        refreshActiveWindow();
    }
}

HyprExtras::SocketPtr HyprExtras::makeRequestJson(
    const QString& request, const std::function<void(bool, QJsonDocument)>& callback) {
    return makeRequest(u"j/"_s + request, [callback](bool success, const QByteArray& response) {
        QJsonParseError err{};
        const auto doc = QJsonDocument::fromJson(response, &err);
        callback(success && err.error == QJsonParseError::NoError, doc);
    });
}

HyprExtras::SocketPtr HyprExtras::makeRequest(
    const QString& request, const std::function<void(bool, QByteArray)>& callback) {
    if (m_requestSocket.isEmpty()) {
        return {};
    }

    auto socket = SocketPtr::create(this);

    QObject::connect(socket.data(), &QLocalSocket::connected, this, [this, socket, request, callback] {
        QObject::connect(socket.data(), &QLocalSocket::readyRead, this, [this, socket, callback] {
            auto sock = socket;
            auto cb = callback;
            auto response = sock->readAll();
            sock->disconnect(this);
            sock->close();
            cb(true, std::move(response));
        });

        socket->write(request.toUtf8());
        socket->flush();
    });

    QObject::connect(socket.data(), &QLocalSocket::errorOccurred, this,
        [this, socket, request, callback](QLocalSocket::LocalSocketError err) {
            auto sock = socket;
            auto cb = callback;
            qCWarning(lcHypr) << "makeRequest: error making request:" << err << "| request:" << request;
            sock->disconnect(this);
            sock->close();
            cb(false, {});
        });

    socket->connectToServer(m_requestSocket);

    return socket;
}

} // namespace caelestia::shell::services::hypr
