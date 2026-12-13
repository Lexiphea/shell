#pragma once

#include <qlist.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qquickitem.h>
#include <qtimer.h>
#include <qvariant.h>

namespace caelestia::shell {

class CUtils : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)

public:
    explicit CUtils(QObject* parent = nullptr);

    // No-op for declaring variable/expression dependencies in QML bindings
    Q_INVOKABLE static void dependency(const QVariant& value);

    // Pass a directory ending in '/' to reuse identical grabs. onSaved receives the resulting file path.
    Q_INVOKABLE void saveItem(
        QQuickItem* target, const QUrl& path, const QJSValue& onSaved = {}, const QJSValue& onFailed = {});
    Q_INVOKABLE void saveItem(QQuickItem* target, const QUrl& path, const QRect& rect, const QJSValue& onSaved = {},
        const QJSValue& onFailed = {});

    Q_INVOKABLE static bool copyFile(const QUrl& source, const QUrl& target, bool overwrite = true);
    Q_INVOKABLE static bool deleteFile(const QUrl& path);
    Q_INVOKABLE static QString toLocalFile(const QUrl& url);

    Q_INVOKABLE static qreal clamp(qreal value, qreal min, qreal max);

    Q_INVOKABLE static QString enumToString(QObject* target, const QString& property, const QVariant& value = {});

    Q_INVOKABLE static QQuickItem* findChild(QQuickItem* root, const QString& name);
    Q_INVOKABLE static QList<QQuickItem*> findChildren(QQuickItem* root, const QString& name);
    Q_INVOKABLE static QList<QQuickItem*> findChildrenMatching(QQuickItem* root, const QString& pattern);

    // Gives memory back after a heavy surface closes: collects JS garbage, optionally drops compiled QML nothing uses
    // any more (for rare windows like Nexus/Lock, not hover drawers whose re-compile adds open latency), and has
    // jemalloc return its freed pages. Runs once things have been quiet for a while, as GC blocks the UI
    Q_INVOKABLE void setPanelsActive(bool active);
    Q_INVOKABLE void scheduleTrim(bool trimComponents = false);
    Q_INVOKABLE void trimMemory(bool trimComponents = false);

    [[nodiscard]] static QString version();
    [[nodiscard]] static QString qtVersion();

private:
    QTimer m_trimTimer;
    bool m_panelsActive = false;
    bool m_trimComponents = false;
};

} // namespace caelestia::shell
