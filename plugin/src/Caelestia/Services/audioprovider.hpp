#pragma once

#include <qqmlintegration.h>
#include <qtimer.h>

#include "service.hpp"

namespace caelestia::shell::services {

class AudioProcessor : public QObject {
    Q_OBJECT

public:
    explicit AudioProcessor(QObject* parent = nullptr);
    ~AudioProcessor() override;

    void init();

public slots:
    void start();
    void stop();

protected:
    virtual void onStart() {}

    virtual void process() = 0;

    // Polls slower while there's nothing to process
    void setIdle(bool idle);

private:
    QTimer* m_timer = nullptr;
};

class AudioProvider : public Service {
    Q_OBJECT

public:
    explicit AudioProvider(QObject* parent = nullptr);
    ~AudioProvider() override;

protected:
    AudioProcessor* m_processor;

    void init();
    [[nodiscard]] bool isThreadRunning() const;

private:
    QThread* m_thread;

    void ensureThread();
    void start() override;
    void stop() override;
};

} // namespace caelestia::shell::services
