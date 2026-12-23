#include "cavaprovider.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qloggingcategory.h>
#include <qstandardpaths.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "audiocollector.hpp"
#include "audiolibs.hpp"
#include "audioprovider.hpp"

namespace {

Q_LOGGING_CATEGORY(lcCava, "caelestia.services.cava", QtInfoMsg)

using Qt::StringLiterals::operator""_s;

QByteArray wisdomPath() {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + u"/caelestia"_s;
    QDir().mkpath(dir);
    return QFile::encodeName(dir + u"/fftw-wisdom"_s);
}

} // namespace

namespace caelestia::shell::services {

CavaProcessor::CavaProcessor(QObject* parent)
    : AudioProcessor(parent)
    , m_plan(nullptr)
    , m_in(nullptr)
    , m_out(nullptr)
    , m_bars(0) {};

CavaProcessor::~CavaProcessor() {
    cleanup();
    delete[] m_in;
}

void CavaProcessor::onStart() {
    m_started = true;
    if (!m_in) {
        m_in = new double[ac::k_bufferSize];
    }
    if (m_bars > 0 && !m_plan) {
        initPlan();
    }
}

void CavaProcessor::process() {
    if (!m_plan || !m_in) {
        return;
    }

    // cava keeps its own window and wants only the new samples. With none it still lets the bars fall
    const int count = static_cast<int>(AudioCollector::instance().readNew(m_in, ac::k_bufferSize, m_cursor));

    // Once silence has let the bars fall, more of it changes nothing, so skip cava and poll slower until sound returns
    const bool settled = m_values.size() == m_bars && std::ranges::all_of(m_values, [](double value) {
        return value < 1e-3;
    }) && std::all_of(m_in, m_in + count, [](double sample) {
        return std::fpclassify(sample) == FP_ZERO;
    });
    setIdle(settled);
    if (settled) {
        return;
    }

    m_cava->execute(m_in, count, m_out, m_plan);

    // Apply monstercat filter
    m_scratch.resize(m_bars);

    // Left to right pass
    const double inv = 1.0 / 1.5;
    double carry = 0.0;
    for (int i = 0; i < m_bars; ++i) {
        carry = std::max(m_out[i], carry * inv);
        m_scratch[i] = carry;
    }

    // Right to left pass and combine
    carry = 0.0;
    for (int i = m_bars - 1; i >= 0; --i) {
        carry = std::max(m_out[i], carry * inv);
        m_scratch[i] = std::max(m_scratch[i], carry);
    }

    // Update values
    if (m_scratch != m_values) {
        m_values = m_scratch;
        emit valuesChanged(m_values);
    }
}

void CavaProcessor::initPlan() {
    cleanup();
    if (!m_cava) {
        m_cava = audiolibs::cava();
    }
    if (m_bars > 0 && m_cava) {
        // cava plans its FFTs with FFTW_MEASURE, which times candidate algorithms for ~0.3s of CPU on every start.
        // FFTW wisdom keeps the winners, so only the first start measures. Nothing else here uses double precision FFTW
        const QByteArray wisdom = wisdomPath();
        m_cava->importWisdom(wisdom.constData());
        m_plan = m_cava->init(m_bars, ac::k_sampleRate, 1, 1, 0.85, 50, 10000);
        m_cava->exportWisdom(wisdom.constData());
        m_out = new double[static_cast<size_t>(m_bars)];
        m_scratch.resize(m_bars);
    }
}

void CavaProcessor::setBars(int bars) {
    if (m_bars == bars) {
        return;
    }

    m_bars = bars;
    if (m_started) {
        initPlan();
    }
}

void CavaProcessor::cleanup() {
    if (m_plan) {
        m_cava->destroy(m_plan);
        m_plan = nullptr;
    }

    if (m_out) {
        delete[] m_out;
        m_out = nullptr;
    }
}

CavaProvider::CavaProvider(QObject* parent)
    : AudioProvider(parent)
    , m_bars(0)
    , m_values(m_bars, 0.0) {
    m_processor = new CavaProcessor();
    init();

    connect(static_cast<CavaProcessor*>(m_processor), &CavaProcessor::valuesChanged, this, &CavaProvider::updateValues);
}

int CavaProvider::bars() const {
    return m_bars;
}

void CavaProvider::setBars(int bars) {
    if (bars < 0) {
        qCWarning(lcCava) << "setBars: bars must be greater than 0. Setting to 0.";
        bars = 0;
    }

    if (m_bars == bars) {
        return;
    }

    m_values.resize(bars, 0.0);
    m_bars = bars;
    emit barsChanged();
    emit valuesChanged();

    if (isThreadRunning()) {
        QMetaObject::invokeMethod(
            static_cast<CavaProcessor*>(m_processor), &CavaProcessor::setBars, Qt::QueuedConnection, bars);
    } else {
        static_cast<CavaProcessor*>(m_processor)->setBars(bars);
    }
}

QVector<double> CavaProvider::values() const {
    return m_values;
}

void CavaProvider::updateValues(const QVector<double>& values) {
    if (values != m_values) {
        m_values = values;
        emit valuesChanged();
    }
}

} // namespace caelestia::shell::services
