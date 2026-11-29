#include "beattracker.hpp"

#include <algorithm>

#include "audiocollector.hpp"
#include "audioprovider.hpp"

namespace caelestia::shell::services {

BeatProcessor::BeatProcessor(QObject* parent)
    : AudioProcessor(parent) {}

BeatProcessor::~BeatProcessor() {
    if (m_tempo) {
        del_aubio_tempo(m_tempo);
    }
    if (m_in) {
        del_fvec(m_in);
    }
    if (m_out) {
        del_fvec(m_out);
    }
}

void BeatProcessor::onStart() {
    if (!m_tempo) {
        m_tempo = new_aubio_tempo("default", 1024, ac::k_chunkSize, ac::k_sampleRate);
    }
    if (!m_in) {
        m_in = new_fvec(ac::k_chunkSize);
    }
    if (!m_out) {
        m_out = new_fvec(2);
    }
    m_silentHops = 0;
}

void BeatProcessor::process() {
    if (!m_tempo || !m_in) {
        return;
    }

    // aubio expects each call to bring exactly one hop of new samples
    bool gotSamples = false;
    for (;;) {
        const quint32 read =
            AudioCollector::instance().readNew(m_in->data + m_filled, ac::k_chunkSize - m_filled, m_cursor);
        m_filled += read;
        if (read > 0) {
            gotSamples = true;
        }
        if (m_filled < ac::k_chunkSize) {
            if (!gotSamples && m_silentHops >= 4) {
                setIdle(true);
            }
            return;
        }

        m_filled = 0;
        const bool silent = std::all_of(m_in->data, m_in->data + ac::k_chunkSize, [](smpl_t sample) {
            return qFuzzyIsNull(sample);
        });
        if (silent) {
            if (++m_silentHops >= 4) {
                setIdle(true);
                continue;
            }
        } else {
            m_silentHops = 0;
            setIdle(false);
        }

        aubio_tempo_do(m_tempo, m_in, m_out);
        if (!qFuzzyIsNull(m_out->data[0])) {
            emit beat(aubio_tempo_get_bpm(m_tempo));
        }
    }
}

BeatTracker::BeatTracker(QObject* parent)
    : AudioProvider(parent)
    , m_bpm(120) {
    m_processor = new BeatProcessor();
    init();

    connect(static_cast<BeatProcessor*>(m_processor), &BeatProcessor::beat, this, &BeatTracker::updateBpm);
}

smpl_t BeatTracker::bpm() const {
    return m_bpm;
}

void BeatTracker::updateBpm(smpl_t bpm) {
    if (!qFuzzyCompare(bpm + 1.0f, m_bpm + 1.0f)) {
        m_bpm = bpm;
        emit bpmChanged();
    }
}

} // namespace caelestia::shell::services
