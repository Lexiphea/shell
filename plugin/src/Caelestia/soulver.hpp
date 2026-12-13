#pragma once

#include <qhash.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>

class QProcess;

namespace caelestia::shell {

// Natural language calculator backed by SoulverCore (the engine behind Raycast's calculator). SoulverCore runs in the
// caelestia-soulver helper process, started on demand and closed after a minute unused, so its Swift runtime is never
// loaded into the shell. libSoulverWrapper.so (soulver-cpp) is loaded by the helper, so it is an optional dependency.
class Soulver : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Bumped whenever an answer arrives, so bindings calling eval() can depend on it
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    explicit Soulver(QObject* parent = nullptr);
    ~Soulver() override;

    [[nodiscard]] int revision() const;

    // Returns { value, type }, or null if the expression isn't a calculation. Uncached expressions are sent to the
    // helper and return the last answer until theirs arrives (bumping revision), so typing never waits on it
    [[nodiscard]] Q_INVOKABLE QVariant eval(const QString& expr);

signals:
    void revisionChanged();

private:
    void start();
    void stop();
    void reset();
    void send(const QString& expr);
    void readAnswers();
    void onFinished(QProcess* proc, int code, bool crashed);

    QProcess* m_proc = nullptr;
    QTimer m_idleTimer;
    QHash<QString, QVariant> m_cache;
    QVariant m_last;
    QString m_lastQuery;
    QString m_inFlight;
    QString m_queued;
    bool m_hasInFlight = false;
    bool m_answered = false;
    bool m_unavailable = false;
    int m_revision = 0;
};

} // namespace caelestia::shell
