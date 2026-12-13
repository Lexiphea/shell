#pragma once

#include <qqmlintegration.h>

#include <aubio/aubio.h>

#include "audiolibs.hpp"
#include "audioprovider.hpp"

namespace caelestia::shell::services {

class BeatProcessor : public AudioProcessor {
    Q_OBJECT

public:
    explicit BeatProcessor(QObject* parent = nullptr);
    ~BeatProcessor() override;

signals:
    void beat(smpl_t bpm);

protected:
    void onStart() override;
    void process() override;

private:
    const audiolibs::Aubio* m_aubio = nullptr;
    aubio_tempo_t* m_tempo = nullptr;
    fvec_t* m_in = nullptr;
    fvec_t* m_out = nullptr;
    quint64 m_cursor = 0;
    quint32 m_filled = 0; // Samples gathered in m_in towards the next hop
    int m_silentHops = 0;
};

class BeatTracker : public AudioProvider {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(smpl_t bpm READ bpm NOTIFY bpmChanged)

public:
    explicit BeatTracker(QObject* parent = nullptr);

    [[nodiscard]] smpl_t bpm() const;

signals:
    void bpmChanged();

private:
    smpl_t m_bpm;

    void updateBpm(smpl_t bpm);
};

} // namespace caelestia::shell::services
