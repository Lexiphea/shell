#include "hyprextras.hpp"

#include <qdir.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalsocket.h>
#include <qloggingcategory.h>
#include <qvariant.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "hyprdevices.hpp"

namespace {

Q_LOGGING_CATEGORY(lcHypr, "caelestia.services.hypr", QtInfoMsg)

struct ParsedWindow {
    QByteArrayView address;
    QByteArrayView workspaceRaw;
    bool workspaceEscaped = false;
    int monitor = -1;
    int fullscreen = 0;
    bool mapped = true;
    bool hasAt = false;
    bool hasSize = false;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    [[nodiscard]] bool isValid() const { return hasAt && hasSize && !address.isEmpty(); }
};

enum class ObjectScanResult : std::uint8_t {
    Matched,
    Skipped,
    Error,
};

// Streaming RFC 8259 JSON scanner for Hyprland j/activewindow and j/clients payloads: zero heap allocations
struct JsonWindowScanner {
    const char* p = nullptr;
    const char* end = nullptr;

    JsonWindowScanner(const char* data, qsizetype size)
        : p(data)
        , end(data + size) {}

    void skipWs() {
        while (p < end) {
            const char c = *p;
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
                ++p;
            else
                break;
        }
    }

    bool consumeChar(char ch) {
        skipWs();
        if (p < end && *p == ch) {
            ++p;
            return true;
        }
        return false;
    }

    bool parseRawString(QByteArrayView& out, bool& escaped) {
        skipWs();
        if (p >= end || *p != '"')
            return false;
        ++p;
        const char* const start = p;
        escaped = false;
        while (p < end) {
            const char c = *p;
            if (c == '\\') {
                escaped = true;
                p += 2;
                if (p > end)
                    return false;
            } else if (c == '"') {
                out = QByteArrayView(start, p - start);
                ++p;
                return true;
            } else {
                ++p;
            }
        }
        return false;
    }

    bool skipString() {
        if (p >= end || *p != '"')
            return false;
        ++p;
        while (p < end) {
            const char c = *p;
            if (c == '\\') {
                p += 2;
                if (p > end)
                    return false;
            } else if (c == '"') {
                ++p;
                return true;
            } else {
                ++p;
            }
        }
        return false;
    }

    bool skipContainerFromDepth(int depth) {
        while (p < end && depth > 0) {
            const char c = *p;
            if (c == '"') {
                if (!skipString())
                    return false;
            } else if (c == '{' || c == '[') {
                ++depth;
                ++p;
            } else if (c == '}' || c == ']') {
                --depth;
                ++p;
            } else {
                ++p;
            }
        }
        return depth == 0;
    }

    bool skipValue() {
        skipWs();
        if (p >= end)
            return false;
        const char c = *p;
        if (c == '"')
            return skipString();
        if (c == '{' || c == '[') {
            ++p;
            return skipContainerFromDepth(1);
        }
        const char* const start = p;
        while (p < end) {
            const char ch = *p;
            if (ch == ',' || ch == '}' || ch == ']' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')
                break;
            ++p;
        }
        return p > start;
    }

    bool parseInt(int& out) {
        skipWs();
        if (p >= end)
            return false;
        const auto res = std::from_chars(p, end, out);
        if (res.ec != std::errc{})
            return false;
        p = res.ptr;
        return true;
    }

    bool parseDouble(double& out) {
        skipWs();
        if (p >= end)
            return false;
        const auto res = std::from_chars(p, end, out);
        if (res.ec != std::errc{})
            return false;
        p = res.ptr;
        return true;
    }

    bool parseBool(bool& out) {
        skipWs();
        const auto rem = end - p;
        if (rem >= 4 && std::memcmp(p, "true", 4) == 0) {
            out = true;
            p += 4;
            return true;
        }
        if (rem >= 5 && std::memcmp(p, "false", 5) == 0) {
            out = false;
            p += 5;
            return true;
        }
        return false;
    }

    bool parsePair(double& a, double& b) {
        if (!consumeChar('['))
            return false;
        if (!parseDouble(a))
            return false;
        if (!consumeChar(','))
            return false;
        if (!parseDouble(b))
            return false;
        return consumeChar(']');
    }

    bool parseWorkspaceObject(QByteArrayView& nameOut, bool& escapedOut) {
        if (!consumeChar('{'))
            return false;
        if (consumeChar('}'))
            return true;
        while (true) {
            QByteArrayView key;
            bool keyEsc = false;
            if (!parseRawString(key, keyEsc) || !consumeChar(':'))
                return false;
            if (!keyEsc && key == "name") {
                if (!parseRawString(nameOut, escapedOut))
                    return false;
            } else if (!skipValue()) {
                return false;
            }
            if (consumeChar('}'))
                return true;
            if (!consumeChar(','))
                return false;
        }
    }

    // NOLINTNEXTLINE(readability-function-cognitive-complexity)
    ObjectScanResult parseWindowObject(ParsedWindow& out, QByteArrayView filterAddr = {}) {
        out = ParsedWindow{};
        if (!consumeChar('{'))
            return ObjectScanResult::Error;
        if (consumeChar('}'))
            return filterAddr.isEmpty() ? ObjectScanResult::Matched : ObjectScanResult::Skipped;

        while (true) {
            QByteArrayView key;
            bool keyEsc = false;
            if (!parseRawString(key, keyEsc) || !consumeChar(':'))
                return ObjectScanResult::Error;

            if (!keyEsc && key == "address") {
                bool addrEsc = false;
                if (!parseRawString(out.address, addrEsc))
                    return ObjectScanResult::Error;
                if (!filterAddr.isEmpty() && (addrEsc || out.address != filterAddr)) {
                    return skipContainerFromDepth(1) ? ObjectScanResult::Skipped : ObjectScanResult::Error;
                }
            } else if (!keyEsc && key == "mapped") {
                if (!parseBool(out.mapped))
                    return ObjectScanResult::Error;
            } else if (!keyEsc && key == "monitor") {
                if (!parseInt(out.monitor))
                    return ObjectScanResult::Error;
            } else if (!keyEsc && key == "fullscreen") {
                skipWs();
                bool fsBool = false;
                if (p < end && (*p == 't' || *p == 'f')) {
                    if (!parseBool(fsBool))
                        return ObjectScanResult::Error;
                    out.fullscreen = fsBool ? 1 : 0;
                } else if (!parseInt(out.fullscreen)) {
                    return ObjectScanResult::Error;
                }
            } else if (!keyEsc && key == "at") {
                if (!parsePair(out.x, out.y))
                    return ObjectScanResult::Error;
                out.hasAt = true;
            } else if (!keyEsc && key == "size") {
                if (!parsePair(out.width, out.height))
                    return ObjectScanResult::Error;
                out.hasSize = true;
            } else if (!keyEsc && key == "workspace") {
                if (!parseWorkspaceObject(out.workspaceRaw, out.workspaceEscaped))
                    return ObjectScanResult::Error;
            } else if (!skipValue()) {
                return ObjectScanResult::Error;
            }

            if (consumeChar('}')) {
                if (!filterAddr.isEmpty() && out.address != filterAddr)
                    return ObjectScanResult::Skipped;
                return ObjectScanResult::Matched;
            }
            if (!consumeChar(','))
                return ObjectScanResult::Error;
        }
    }

    bool findClientByAddress(QByteArrayView targetAddr, ParsedWindow& out) {
        if (!consumeChar('['))
            return false;
        if (consumeChar(']'))
            return false;
        while (true) {
            const auto res = parseWindowObject(out, targetAddr);
            if (res == ObjectScanResult::Matched)
                return out.isValid();
            if (res == ObjectScanResult::Error)
                return false;
            if (consumeChar(']'))
                return false;
            if (!consumeChar(','))
                return false;
        }
    }
};

QString decodeJsonString(QByteArrayView raw, bool escaped) {
    if (!escaped)
        return QString::fromUtf8(raw.data(), raw.size());
    QByteArray wrapped;
    wrapped.reserve(raw.size() + 4);
    wrapped.append("[\"");
    wrapped.append(raw.data(), raw.size());
    wrapped.append("\"]");
    QJsonParseError err{};
    const auto doc = QJsonDocument::fromJson(wrapped, &err);
    if (err.error == QJsonParseError::NoError && doc.isArray())
        return doc.array().at(0).toString();
    return QString::fromUtf8(raw.data(), raw.size());
}

bool matchesActiveWindow(const caelestia::shell::services::hypr::HyprActiveWindow& cur, const ParsedWindow& p) {
    if (!p.isValid()) {
        return cur.address.isEmpty() && cur.monitor == -1 && cur.fullscreen == 0 && !cur.mapped &&
               cur.workspace.isEmpty() && std::abs(cur.x) < 1e-6 && std::abs(cur.y) < 1e-6 &&
               std::abs(cur.width) < 1e-6 && std::abs(cur.height) < 1e-6;
    }
    if (cur.monitor != p.monitor || cur.fullscreen != p.fullscreen || cur.mapped != p.mapped ||
        std::abs(cur.x - p.x) >= 1e-6 || std::abs(cur.y - p.y) >= 1e-6 || std::abs(cur.width - p.width) >= 1e-6 ||
        std::abs(cur.height - p.height) >= 1e-6) {
        return false;
    }
    if (cur.address != QUtf8StringView(p.address.data(), p.address.size()))
        return false;
    if (!p.workspaceEscaped)
        return cur.workspace == QUtf8StringView(p.workspaceRaw.data(), p.workspaceRaw.size());
    return cur.workspace == decodeJsonString(p.workspaceRaw, true);
}

caelestia::shell::services::hypr::HyprActiveWindow toActiveWindow(const ParsedWindow& p) {
    caelestia::shell::services::hypr::HyprActiveWindow out;
    if (!p.isValid())
        return out;
    out.address = QString::fromUtf8(p.address.data(), p.address.size());
    out.monitor = p.monitor;
    out.fullscreen = p.fullscreen;
    out.mapped = p.mapped;
    out.workspace = decodeJsonString(p.workspaceRaw, p.workspaceEscaped);
    out.x = p.x;
    out.y = p.y;
    out.width = p.width;
    out.height = p.height;
    return out;
}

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

    m_activeWindowSocket = new QLocalSocket(this);
    m_activeWindowBuf.reserve(1024);
    QObject::connect(m_activeWindowSocket, &QLocalSocket::connected, this, [this] {
        static constexpr char k_req[] = "j/activewindow";
        m_activeWindowSocket->write(k_req, sizeof(k_req) - 1);
        m_activeWindowSocket->flush();
    });
    QObject::connect(m_activeWindowSocket, &QLocalSocket::readyRead, this, [this] {
        m_activeWindowBuf.append(m_activeWindowSocket->readAll());
    });
    QObject::connect(m_activeWindowSocket, &QLocalSocket::disconnected, this, [this] {
        if (!m_activeWindowInFlight)
            return;
        m_activeWindowBuf.append(m_activeWindowSocket->readAll());
        finishActiveWindowRequest(!m_activeWindowBuf.isEmpty());
    });
    QObject::connect(
        m_activeWindowSocket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError err) {
            if (err == QLocalSocket::PeerClosedError)
                return;
            if (!m_activeWindowInFlight)
                return;
            qCWarning(lcHypr) << "refreshActiveWindow: socket error:" << err;
            m_activeWindowSocket->abort();
            finishActiveWindowRequest(false);
        });

    m_clientQuerySocket = new QLocalSocket(this);
    m_clientQueryBuf.reserve(16384);
    QObject::connect(m_clientQuerySocket, &QLocalSocket::connected, this, [this] {
        static constexpr char k_req[] = "j/clients";
        m_clientQuerySocket->write(k_req, sizeof(k_req) - 1);
        m_clientQuerySocket->flush();
    });
    QObject::connect(m_clientQuerySocket, &QLocalSocket::readyRead, this, [this] {
        m_clientQueryBuf.append(m_clientQuerySocket->readAll());
    });
    QObject::connect(m_clientQuerySocket, &QLocalSocket::disconnected, this, [this] {
        if (!m_clientQueryInFlight)
            return;
        m_clientQueryBuf.append(m_clientQuerySocket->readAll());
        finishClientQuery(!m_clientQueryBuf.isEmpty());
    });
    QObject::connect(
        m_clientQuerySocket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError err) {
            if (err == QLocalSocket::PeerClosedError)
                return;
            if (!m_clientQueryInFlight)
                return;
            qCWarning(lcHypr) << "queryClient: socket error:" << err;
            m_clientQuerySocket->abort();
            finishClientQuery(false);
        });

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

HyprActiveWindow HyprExtras::activeWindow() const {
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
    if (!m_activeWindowSocket) {
        return;
    }
    if (m_activeWindowInFlight) {
        m_activeWindowPending = true;
        return;
    }

    m_activeWindowInFlight = true;
    m_activeWindowPending = false;
    m_activeWindowBuf.clear();
    m_activeWindowSocket->connectToServer(m_requestSocket);
}

void HyprExtras::finishActiveWindowRequest(bool success) {
    m_activeWindowInFlight = false;
    if (success && m_activeWindowBuf != m_lastActiveWindowRaw) {
        m_lastActiveWindowRaw = m_activeWindowBuf;
        JsonWindowScanner scanner(m_activeWindowBuf.constData(), m_activeWindowBuf.size());
        ParsedWindow parsed;
        if (scanner.parseWindowObject(parsed) == ObjectScanResult::Matched &&
            !matchesActiveWindow(m_activeWindow, parsed)) {
            m_activeWindow = toActiveWindow(parsed);
            emit activeWindowChanged();
        }
    }

    if (m_activeWindowPending) {
        m_activeWindowPending = false;
        refreshActiveWindow();
    }
}

int HyprExtras::queryClient(const QString& address) {
    if (!m_clientQuerySocket || address.isEmpty())
        return 0;

    if (++m_clientQuerySeq <= 0)
        m_clientQuerySeq = 1;
    const int reqId = m_clientQuerySeq;
    QByteArray addrUtf8 = address.toUtf8();

    if (m_clientQueryInFlight) {
        m_pendingClientQueryId = reqId;
        m_pendingClientQueryAddr = std::move(addrUtf8);
        m_clientQueryPending = true;
        return reqId;
    }

    startClientQuery(reqId, std::move(addrUtf8));
    return reqId;
}

void HyprExtras::startClientQuery(int requestId, QByteArray address) {
    m_clientQueryInFlight = true;
    m_clientQueryPending = false;
    m_clientQueryId = requestId;
    m_clientQueryAddr = std::move(address);
    m_clientQueryBuf.clear();
    m_clientQuerySocket->connectToServer(m_requestSocket);
}

void HyprExtras::finishClientQuery(bool success) {
    m_clientQueryInFlight = false;
    const int reqId = m_clientQueryId;

    HyprActiveWindow result;
    if (success) {
        JsonWindowScanner scanner(m_clientQueryBuf.constData(), m_clientQueryBuf.size());
        ParsedWindow parsed;
        if (scanner.findClientByAddress(m_clientQueryAddr, parsed))
            result = toActiveWindow(parsed);
    }
    emit clientQueried(reqId, result);

    if (m_clientQueryPending) {
        const int nextId = m_pendingClientQueryId;
        QByteArray nextAddr = std::move(m_pendingClientQueryAddr);
        m_clientQueryPending = false;
        startClientQuery(nextId, std::move(nextAddr));
    }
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
    bool needActiveWindowRefresh = false;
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
        handleEvent(QByteArrayView(rawEvent.data(), sep), needActiveWindowRefresh);
    }
    if (needActiveWindowRefresh) {
        refreshActiveWindow();
    }
}

void HyprExtras::handleEvent(QByteArrayView event, bool& needActiveWindowRefresh) {
    static constexpr std::array<QByteArrayView, 9> k_activeWindowEvents = {
        "activewindowv2",
        "openwindow",
        "closewindow",
        "movewindowv2",
        "fullscreen",
        "changefloatingmode",
        "workspacev2",
        "activespecial",
        "focusedmonv2",
    };
    if (event == "configreloaded") {
        refreshOptions();
    } else if (event == "activelayout") {
        refreshDevices();
    } else if (!needActiveWindowRefresh &&
               std::ranges::find(k_activeWindowEvents, event) != k_activeWindowEvents.end()) {
        needActiveWindowRefresh = true;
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
            // Disconnecting can destroy this lambda and its captures, so hold a copy
            // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
            const auto sock = socket;
            const auto cb = callback;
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
            // Disconnecting can destroy this lambda and its captures, so hold a copy
            // NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
            const auto sock = socket;
            const auto cb = callback;
            qCWarning(lcHypr) << "makeRequest: error making request:" << err << "| request:" << request;
            sock->disconnect(this);
            sock->close();
            cb(false, {});
        });

    socket->connectToServer(m_requestSocket);

    return socket;
}

} // namespace caelestia::shell::services::hypr
