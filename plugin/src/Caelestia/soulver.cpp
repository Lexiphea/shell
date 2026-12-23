#include "soulver.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qprocess.h>
#include <qstandardpaths.h>

#include <utility>

namespace caelestia::shell {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr int k_idleMs = 60000;
constexpr qsizetype k_maxCached = 256;

QString helperPath() {
    const auto libDir = qEnvironmentVariable("CAELESTIA_LIB_DIR");
    if (!libDir.isEmpty()) {
        const QFileInfo helper(QDir(libDir).filePath(u"caelestia-soulver"_s));
        if (helper.isExecutable())
            return helper.filePath();
    }
#ifdef CAELESTIA_LIBDIR
    const QFileInfo helper(QDir(QStringLiteral(CAELESTIA_LIBDIR)).filePath(u"caelestia-soulver"_s));
    if (helper.isExecutable())
        return helper.filePath();
#endif
    return {};
}

QVariant parseAnswer(const QJsonObject& json) {
    const auto value = json.value(u"value"_s).toString();
    const auto type = json.value(u"type"_s).toString();
    if (value.isEmpty() || type == u"none"_s)
        return QVariant::fromValue(nullptr);
    return QVariantMap{ { u"value"_s, value }, { u"type"_s, type } };
}

} // namespace

Soulver::Soulver(QObject* parent)
    : QObject(parent)
    , m_last(QVariant::fromValue(nullptr)) {
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(k_idleMs);
    connect(&m_idleTimer, &QTimer::timeout, this, &Soulver::stop);
}

Soulver::~Soulver() {
    if (!m_proc)
        return;
    QProcess* proc = std::exchange(m_proc, nullptr);
    proc->disconnect(this);
    proc->closeWriteChannel();
    if (!proc->waitForFinished(100)) {
        proc->terminate();
        if (!proc->waitForFinished(100))
            proc->kill();
    }
}

int Soulver::revision() const {
    return m_revision;
}

QVariant Soulver::eval(const QString& expr) {
    const auto query = expr.simplified(); // One line per query
    if (m_unavailable || query.isEmpty()) {
        m_last = QVariant::fromValue(nullptr);
        m_lastQuery.clear();
        return QVariant::fromValue(nullptr);
    }

    m_idleTimer.start();
    if (const auto it = m_cache.constFind(query); it != m_cache.cend()) {
        m_last = *it;
        m_lastQuery = query;
        return *it;
    }

    send(query);
    if (!m_lastQuery.isEmpty() && (query.startsWith(m_lastQuery) || m_lastQuery.startsWith(query)))
        return m_last;
    return QVariant::fromValue(nullptr);
}

void Soulver::start() {
    const auto program = helperPath();
    const auto resources = QStandardPaths::locate(
        QStandardPaths::GenericDataLocation, u"soulver-core/resources"_s, QStandardPaths::LocateDirectory);
    if (program.isEmpty() || resources.isEmpty()) {
        qWarning() << "Soulver: unable to find"
                   << (program.isEmpty() ? "the caelestia-soulver helper" : "SoulverCore resources");
        m_unavailable = true;
        return;
    }

    auto* proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    connect(proc, &QProcess::readyReadStandardOutput, this, &Soulver::readAnswers);
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        onFinished(proc, code, status == QProcess::CrashExit);
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            onFinished(proc, -1, true);
    });
    m_answered = false;
    proc->start(program, { resources });
}

void Soulver::stop() {
    if (!m_proc)
        return;
    // Closing stdin lets the helper exit on its own, and finished() deletes it, so nothing waits on it. It's
    // forgotten now so a query arriving meanwhile starts a new one
    std::exchange(m_proc, nullptr)->closeWriteChannel();
    reset();
}

void Soulver::reset() {
    m_hasInFlight = false;
    m_queued.clear();
    m_cache.clear(); // Answers like "now + 1 day" go stale
    m_last = QVariant::fromValue(nullptr);
    m_lastQuery.clear();
}

void Soulver::send(const QString& expr) {
    if (!m_proc)
        start();
    if (!m_proc)
        return;

    // One query in flight; while it runs only the newest one waits, so fast typing never builds a backlog
    if (m_hasInFlight) {
        m_queued = (expr == m_inFlight) ? QString() : expr;
        return;
    }
    m_inFlight = expr;
    m_hasInFlight = true;
    m_queued.clear();
    m_proc->write(expr.toUtf8() + '\n');
}

void Soulver::readAnswers() {
    while (m_proc && m_proc->canReadLine()) {
        // SoulverCore also writes diagnostics to stdout, e.g. when currency rates are offline.
        const auto response = QJsonDocument::fromJson(m_proc->readLine());
        if (!m_hasInFlight || !response.isObject())
            continue;

        const auto answer = parseAnswer(response.object());
        m_answered = true;
        m_hasInFlight = false;
        if (m_cache.size() >= k_maxCached)
            m_cache.clear();
        m_cache.insert(m_inFlight, answer);
        m_last = answer;
        m_lastQuery = m_inFlight;

        if (!m_queued.isEmpty())
            send(std::exchange(m_queued, {}));

        ++m_revision;
        emit revisionChanged();
    }
}

void Soulver::onFinished(QProcess* proc, int code, bool crashed) {
    proc->deleteLater();
    if (proc != m_proc)
        return; // Stopped for being idle

    // Never answering means SoulverCore can't load here, so don't keep respawning it
    if (!m_answered && (crashed || code != 0)) {
        qWarning() << "Soulver: calculator helper failed to start, disabling the calculator";
        m_unavailable = true;
    }

    m_proc = nullptr;
    reset();
    m_idleTimer.stop();
}

} // namespace caelestia::shell
