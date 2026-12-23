#pragma once

#include <qlocalsocket.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qsharedpointer.h>
#include <qstring.h>
#include <qvariant.h>

#include <cmath>

namespace caelestia::shell::services::hypr {

class HyprDevices;

struct HyprActiveWindow {
    Q_GADGET
    QML_VALUE_TYPE(hyprActiveWindow)

    Q_PROPERTY(QString address MEMBER address)
    Q_PROPERTY(int monitor MEMBER monitor)
    Q_PROPERTY(int fullscreen MEMBER fullscreen)
    Q_PROPERTY(bool mapped MEMBER mapped)
    Q_PROPERTY(QString workspace MEMBER workspace)
    Q_PROPERTY(qreal x MEMBER x)
    Q_PROPERTY(qreal y MEMBER y)
    Q_PROPERTY(qreal width MEMBER width)
    Q_PROPERTY(qreal height MEMBER height)

public:
    QString address;
    int monitor = -1;
    int fullscreen = 0;
    bool mapped = false;
    QString workspace;
    qreal x = 0.0;
    qreal y = 0.0;
    qreal width = 0.0;
    qreal height = 0.0;

    [[nodiscard]] bool operator==(const HyprActiveWindow& other) const {
        return address == other.address && monitor == other.monitor && fullscreen == other.fullscreen &&
               mapped == other.mapped && workspace == other.workspace && std::abs(x - other.x) < 1e-6 &&
               std::abs(y - other.y) < 1e-6 && std::abs(width - other.width) < 1e-6 &&
               std::abs(height - other.height) < 1e-6;
    }
};

class HyprExtras : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_MOC_INCLUDE("hyprdevices.hpp")

    Q_PROPERTY(QVariantHash options READ options NOTIFY optionsChanged)
    Q_PROPERTY(
        caelestia::shell::services::hypr::HyprActiveWindow activeWindow READ activeWindow NOTIFY activeWindowChanged)
    Q_PROPERTY(caelestia::shell::services::hypr::HyprDevices* devices READ devices CONSTANT)
    Q_PROPERTY(bool usingLua MEMBER m_usingLua NOTIFY usingLuaChanged)

public:
    explicit HyprExtras(QObject* parent = nullptr);

    [[nodiscard]] QVariantHash options() const;
    [[nodiscard]] HyprActiveWindow activeWindow() const;
    [[nodiscard]] HyprDevices* devices() const;

    Q_INVOKABLE void message(const QString& message);
    Q_INVOKABLE void batchMessage(const QStringList& messages);
    Q_INVOKABLE void applyOptions(const QVariantHash& options);

    Q_INVOKABLE void refreshOptions();
    Q_INVOKABLE void refreshDevices();
    Q_INVOKABLE void refreshActiveWindow();
    Q_INVOKABLE int queryClient(const QString& address);

signals:
    void optionsChanged();
    void activeWindowChanged();
    void clientQueried(int requestId, const caelestia::shell::services::hypr::HyprActiveWindow& window);
    void usingLuaChanged();

private:
    using SocketPtr = QSharedPointer<QLocalSocket>;

    QString m_requestSocket;
    QLocalSocket* m_socket;
    bool m_socketValid;
    bool m_usingLua = false;

    QVariantHash m_options;
    HyprActiveWindow m_activeWindow;
    HyprDevices* const m_devices;

    SocketPtr m_optionsRefresh;
    SocketPtr m_devicesRefresh;
    QLocalSocket* m_activeWindowSocket = nullptr;
    QByteArray m_activeWindowBuf;
    QByteArray m_lastActiveWindowRaw;
    bool m_activeWindowInFlight = false;
    bool m_activeWindowPending = false;

    QLocalSocket* m_clientQuerySocket = nullptr;
    QByteArray m_clientQueryBuf;
    QByteArray m_clientQueryAddr;
    QByteArray m_pendingClientQueryAddr;
    int m_clientQuerySeq = 0;
    int m_clientQueryId = 0;
    int m_pendingClientQueryId = 0;
    bool m_clientQueryInFlight = false;
    bool m_clientQueryPending = false;

    void socketError(QLocalSocket::LocalSocketError error) const;
    void socketStateChanged(QLocalSocket::LocalSocketState state);
    void finishActiveWindowRequest(bool success);
    void finishClientQuery(bool success);
    void startClientQuery(int requestId, QByteArray address);
    void readEvent();
    void handleEvent(QByteArrayView event, bool& needActiveWindowRefresh);

    SocketPtr makeRequestJson(const QString& request, const std::function<void(bool, QJsonDocument)>& callback);
    SocketPtr makeRequest(const QString& request, const std::function<void(bool, QByteArray)>& callback);
};

} // namespace caelestia::shell::services::hypr
