#include "gpu.hpp"

#include <qdir.h>
#include <qdiriterator.h>
#include <qfile.h>
#include <qregularexpression.h>

#include <utility>

#include "config/dashboardconfig.hpp"
#include "config/rootnodes.hpp"
#include "config/serviceconfig.hpp"
#include "sensorslib.hpp"

namespace caelestia::shell::services {

using Qt::StringLiterals::operator""_s;

namespace {

QStringList gpuBusyFiles() {
    static const QRegularExpression k_cardRe(u"^card\\d+$"_s);

    QStringList files;
    QDirIterator it(u"/sys/class/drm"_s, QDir::Dirs | QDir::NoDotAndDotDot);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!k_cardRe.match(it.fileName()).hasMatch()) {
            continue;
        }
        const QString busy = path + u"/device/gpu_busy_percent"_s;
        if (QFile::exists(busy)) {
            files << busy;
        }
    }
    return files;
}

QString cleanName(QString s) {
    static const QRegularExpression k_noise(u"\\(R\\)|\\(TM\\)|Graphics"_s, QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k_spaces(u"\\s+"_s);
    s.replace(k_noise, {});
    s.replace(k_spaces, u" "_s);
    return s.trimmed();
}

QString parseNvidiaName(const QByteArray& out) {
    const QString first = QString::fromUtf8(out).split(u'\n').value(0).trimmed();
    return first.isEmpty() ? QString() : cleanName(first);
}

QString parseGlxinfoName(const QByteArray& out) {
    const QStringList lines = QString::fromUtf8(out).split(u'\n');
    for (const QString& line : lines) {
        const qsizetype idx = line.indexOf(u"Device:"_s);
        if (idx < 0) {
            continue;
        }

        QString rest = line.mid(idx + 7);
        const qsizetype paren = rest.indexOf(u'(');
        if (paren >= 0) {
            rest = rest.left(paren);
        }

        const QString cleaned = cleanName(rest);
        if (!cleaned.isEmpty()) {
            return cleaned;
        }
    }

    return {};
}

QString parseLspciName(const QByteArray& out) {
    static const QRegularExpression k_lineRe(u"vga|3d controller|display"_s, QRegularExpression::CaseInsensitiveOption);

    const QStringList lines = QString::fromUtf8(out).split(u'\n');
    QString match;
    for (const QString& line : lines) {
        if (k_lineRe.match(line).hasMatch()) {
            match = line;
            break;
        }
    }

    if (match.isEmpty()) {
        return {};
    }

    static const QRegularExpression k_bracketRe(u"\\[([^\\]]+)\\][^\\[]*$"_s);
    const auto bracket = k_bracketRe.match(match);
    if (bracket.hasMatch()) {
        return cleanName(bracket.captured(1));
    }

    // Split on a colon followed by whitespace so the PCI slot ("00:02.0") is not
    // mistaken for the class/name separator ("controller: Device").
    static const QRegularExpression k_colonRe(u":\\s+(.+)"_s);
    const auto colon = k_colonRe.match(match);
    if (colon.hasMatch()) {
        return cleanName(colon.captured(1));
    }

    return {};
}

struct NameSource {
    QString program;
    QStringList args;
    QString (*parse)(const QByteArray&);
};

// Name probes in priority order; the first non-empty result wins. Which of them run
// depends on the resolved type.
const std::array<NameSource, 3>& nameSources() {
    static const std::array<NameSource, 3> k_sources = {
        {
            {
                .program = u"nvidia-smi"_s,
                .args = { u"--query-gpu=name"_s, u"--format=csv,noheader"_s },
                .parse = &parseNvidiaName,
            },
            {
                .program = u"glxinfo"_s,
                .args = { u"-B"_s },
                .parse = &parseGlxinfoName,
            },
            {
                .program = u"lspci"_s,
                .args = {},
                .parse = &parseLspciName,
            },
        },
    };
    return k_sources;
}

// Indices within nameSources(): nvidia-smi, then the driver-agnostic probes.
constexpr int k_nvidiaSource = 0;
constexpr int k_firstGenericSource = 1;

} // namespace

Gpu::Gpu(QObject* parent)
    : TickingService(parent) {
    m_busyFiles = gpuBusyFiles();

    // The stream samples on its own clock, so restart it at the new rate
    const auto* dash = caelestia::shell::config::ConfigSingleton::instance()->dashboard();
    QObject::connect(dash, &caelestia::shell::config::DashboardConfig::resourceUpdateIntervalChanged, this, [this] {
        if (m_nvidiaStream) {
            stopNvidiaStream();
            startNvidiaStream();
        }
    });

    const auto* svc = caelestia::shell::config::ConfigSingleton::instance()->services();
    m_userType = svc->gpuType();
    QObject::connect(svc, &caelestia::shell::config::ServiceConfig::gpuTypeChanged, this, [this, svc] {
        const GpuType value = svc->gpuType();
        if (value == m_userType) {
            return;
        }
        m_userType = value;
        resolveGpu();
    });

    resolveGpu();
}

Gpu::~Gpu() {
    if (!m_nvidiaStream) {
        return;
    }
    QProcess* proc = std::exchange(m_nvidiaStream, nullptr);
    proc->disconnect(this);
    proc->terminate();
    if (!proc->waitForFinished(100)) {
        proc->kill();
    }
}

GpuType Gpu::type() const {
    return m_type;
}

QString Gpu::name() const {
    return m_name;
}

bool Gpu::detecting() const {
    return m_detecting;
}

qreal Gpu::percentage() const {
    return m_percentage;
}

qreal Gpu::temperature() const {
    return m_temperature;
}

void Gpu::setType(GpuType value) {
    if (value == m_type) {
        return;
    }
    if (m_type == GpuType::Nvidia) {
        stopNvidiaStream();
    }
    m_nvidiaStreamUnavailable = false;
    m_type = value;
    if (m_type == GpuType::None) {
        resetUsage();
    }
    emit typeChanged();
}

void Gpu::setName(QString value) {
    if (value == m_name) {
        return;
    }
    m_name = std::move(value);
    emit nameChanged();
}

void Gpu::setDetecting(bool value) {
    if (value == m_detecting) {
        return;
    }
    m_detecting = value;
    emit detectingChanged();
}

void Gpu::tick() {
    if (m_type == GpuType::Generic) {
        readGenericUsage();
        readGpuTemperature();
    } else if (m_type == GpuType::Nvidia) {
        if (!m_nvidiaStream && !m_nvidiaStreamUnavailable) {
            startNvidiaStream(); // Also restarts it if it died
        }
    } else {
        resetUsage();
    }
}

void Gpu::resolveGpu() {
    // Supersede any chain still in flight so its callbacks cannot write stale state
    const int generation = ++m_generation;
    m_nvidiaStreamUnavailable = false;

    if (m_userType != GpuType::Auto) {
        setType(m_userType);
    }

    if (m_userType == GpuType::None) {
        setName({});
        setDetecting(false);
        return;
    }

    setName({});
    setDetecting(true);
    tryNameSource(m_userType == GpuType::Generic ? k_firstGenericSource : k_nvidiaSource, generation);
}

int Gpu::probeEnd() const {
    return m_userType == GpuType::Nvidia ? k_firstGenericSource : static_cast<int>(nameSources().size());
}

void Gpu::tryNameSource(int index, int generation) {
    const NameSource& src = nameSources().at(static_cast<std::size_t>(index));
    runProcess(src.program, src.args, [this, index, generation, parse = src.parse](const QByteArray& out) {
        finishNameSource(index, generation, parse(out));
    });
}

void Gpu::finishNameSource(int index, int generation, QString name) {
    if (generation != m_generation) {
        return; // superseded by a newer resolution
    }

    // Under Auto the NVIDIA name probe doubles as the type probe: a non-empty result
    // means an NVIDIA GPU is present and queryable.
    if (m_userType == GpuType::Auto && index == k_nvidiaSource) {
        if (!name.isEmpty())
            setType(GpuType::Nvidia);
        else
            setType(m_busyFiles.isEmpty() ? GpuType::None : GpuType::Generic);

        if (m_type == GpuType::None) {
            setName({});
            setDetecting(false);
            return;
        }
    }

    if (!name.isEmpty()) {
        setName(std::move(name));
        setDetecting(false);
        return;
    }

    // Fall through to the next applicable source
    const int next = index + 1;
    if (next < probeEnd()) {
        tryNameSource(next, generation);
    } else {
        setName({});
        setDetecting(false);
    }
}

void Gpu::runProcess(const QString& program, const QStringList& args, std::function<void(const QByteArray&)> callback) {
    auto* proc = new QProcess(this);
    proc->setStandardErrorFile(QProcess::nullDevice());

    // Deliver the result exactly once, then tear the process down. A crash, a missing
    // binary or a failed run yields empty output so the caller can fall through
    // gracefully: only FailedToStart skips finished(), and a crash reports CrashExit there.
    const auto finish = [proc, callback = std::move(callback)](const QByteArray& out) {
        callback(out);
        proc->deleteLater();
    };

    QObject::connect(proc, &QProcess::finished, this, [finish, proc](int code, QProcess::ExitStatus status) {
        const bool ok = status == QProcess::NormalExit && code == 0; // Fail on crashes and non-zero exit codes
        finish(ok ? proc->readAllStandardOutput() : QByteArray());
    });
    QObject::connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            finish(QByteArray());
        }
    });

    proc->start(program, args);
}

void Gpu::readGenericUsage() {
    qreal sum = 0.0;
    int count = 0;
    for (const QString& path : std::as_const(m_busyFiles)) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            continue;
        }
        bool ok = false;
        const qreal v = f.readAll().trimmed().toDouble(&ok);
        f.close();
        if (ok) {
            sum += v;
            ++count;
        }
    }
    setPercentage(count > 0 ? sum / count / 100.0 : 0.0);
}

void Gpu::stopped() {
    stopNvidiaStream();
}

// One long-running nvidia-smi samples at the update interval while something shows GPU stats, and is stopped with the
// last user. Loading NVML in the shell instead would keep libcuda, a CUDA thread and ~22 MB of heap that nvmlShutdown()
// never gives back, for the rest of the session. Starting nvidia-smi per tick cost ~15 ms of CPU, most of it
// initialising NVML, where the stream is under 1 ms per sample.
void Gpu::startNvidiaStream() {
    const int interval = caelestia::shell::config::ConfigSingleton::instance()->dashboard()->resourceUpdateInterval();

    auto* proc = new QProcess(this);
    m_nvidiaStream = proc;
    proc->setStandardErrorFile(QProcess::nullDevice());

    QObject::connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc] {
        while (proc->canReadLine()) {
            // "<usage>, <temperature>", either of which may be "[N/A]" if the GPU doesn't report it
            const QList<QByteArray> fields = proc->readLine().split(',');
            bool ok = false;
            if (const qreal usage = fields.value(0).trimmed().toDouble(&ok); ok) {
                setPercentage(usage / 100.0);
            }
            if (const qreal temp = fields.value(1).trimmed().toDouble(&ok); ok) {
                setTemperature(temp);
            }
        }
    });
    QObject::connect(proc, &QProcess::finished, this, [this, proc] {
        if (m_nvidiaStream == proc) {
            m_nvidiaStream = nullptr; // Died on its own, so the next tick starts another
        }
        proc->deleteLater();
    });
    QObject::connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            if (m_nvidiaStream == proc) {
                m_nvidiaStream = nullptr;
                m_nvidiaStreamUnavailable = true;
            }
            proc->deleteLater();
        }
    });

    const QStringList args{
        u"-i"_s,
        u"0"_s,
        u"--query-gpu=utilization.gpu,temperature.gpu"_s,
        u"--format=csv,noheader,nounits"_s,
        u"-lms"_s,
        QString::number(qMax(interval, 100)),
    };
    proc->start(u"nvidia-smi"_s, args);
}

void Gpu::stopNvidiaStream() {
    if (!m_nvidiaStream) {
        return;
    }
    // Drop readings from here on; finished() deletes it once it has exited, so the UI thread never waits on it
    QProcess* proc = std::exchange(m_nvidiaStream, nullptr);
    QObject::disconnect(proc, &QProcess::readyReadStandardOutput, this, nullptr);
    proc->terminate();
}

void Gpu::readGpuTemperature() {
    setTemperature(sensorslib::gpuPciAverageTemp().value_or(0.0));
}

void Gpu::resetUsage() {
    setPercentage(0.0);
    setTemperature(0.0);
}

void Gpu::setPercentage(qreal value) {
    if (std::abs(value - m_percentage) > 0.0001) {
        m_percentage = value;
        emit percentageChanged();
    }
}

void Gpu::setTemperature(qreal value) {
    if (std::abs(value - m_temperature) > 0.05) {
        m_temperature = value;
        emit temperatureChanged();
    }
}

} // namespace caelestia::shell::services
