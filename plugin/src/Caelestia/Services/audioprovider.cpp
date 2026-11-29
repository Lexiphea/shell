#include "audioprovider.hpp"

#include <qloggingcategory.h>
#include <qthread.h>

#include "audiocollector.hpp"
#include "service.hpp"

namespace {

Q_LOGGING_CATEGORY(lcAp, "caelestia.services.ap", QtInfoMsg)

} // namespace

namespace caelestia::shell::services {

AudioProcessor::AudioProcessor(QObject* parent)
    : QObject(parent) {}

AudioProcessor::~AudioProcessor() {
    stop();
}

void AudioProcessor::init() {
    m_timer = new QTimer(this);
    setIdle(false);
    connect(m_timer, &QTimer::timeout, this, &AudioProcessor::process);
}

void AudioProcessor::setIdle(bool idle) {
    m_timer->setInterval(idle ? 100 : static_cast<int>(ac::k_chunkSize * 1000.0 / ac::k_sampleRate));
}

void AudioProcessor::start() {
    if (!m_timer) {
        init();
    }
    onStart();
    QMetaObject::invokeMethod(&AudioCollector::instance(), &AudioCollector::ref, Qt::QueuedConnection, this);
    if (m_timer) {
        m_timer->start();
    }
}

void AudioProcessor::stop() {
    if (m_timer) {
        m_timer->stop();
    }
    QMetaObject::invokeMethod(&AudioCollector::instance(), &AudioCollector::unref, Qt::QueuedConnection, this);
}

AudioProvider::AudioProvider(QObject* parent)
    : Service(parent)
    , m_processor(nullptr)
    , m_thread(nullptr) {}

AudioProvider::~AudioProvider() {
    if (m_thread) {
        m_thread->quit();
        m_thread->wait();
    } else {
        delete m_processor;
    }
}

void AudioProvider::init() {
    if (!m_processor) {
        qCWarning(lcAp) << "init: attempted to init with no processor set";
    }
}

bool AudioProvider::isThreadRunning() const {
    return m_thread != nullptr;
}

void AudioProvider::ensureThread() {
    if (m_thread || !m_processor) {
        return;
    }

    m_thread = new QThread(this);
    m_processor->moveToThread(m_thread);

    connect(m_thread, &QThread::finished, m_processor, &AudioProcessor::deleteLater);
    connect(m_thread, &QThread::finished, m_thread, &QThread::deleteLater);

    m_thread->start();
}

void AudioProvider::start() {
    if (m_processor) {
        AudioCollector::instance(); // Create instance on main thread
        ensureThread();
        QMetaObject::invokeMethod(m_processor, &AudioProcessor::start, Qt::QueuedConnection);
    }
}

void AudioProvider::stop() {
    if (m_processor && m_thread) {
        QMetaObject::invokeMethod(m_processor, &AudioProcessor::stop, Qt::QueuedConnection);
    }
}

} // namespace caelestia::shell::services
