#include "sensorslib.hpp"

#include <qloggingcategory.h>

#include <sensors/sensors.h>

#include <atomic>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace {

Q_LOGGING_CATEGORY(lcSensorsLib, "caelestia.services.sensorslib", QtInfoMsg)

} // namespace

namespace caelestia::shell::services::sensorslib {

namespace {

struct TempHandle {
    const sensors_chip_name* chip;
    int subfeatureNumber;
};

struct CachedHandles {
    std::vector<TempHandle> cpuPrimary;
    std::vector<TempHandle> cpuFallback;
    std::vector<TempHandle> gpuPrimary;
    std::vector<TempHandle> gpuFallback;
};

CachedHandles& cachedHandles() {
    static CachedHandles s_handles;
    return s_handles;
}

std::atomic<bool> g_initOk{ false };
std::once_flag g_initFlag;

[[nodiscard]] std::optional<double> readTempHandle(const TempHandle& handle) {
    double value = 0.0;
    if (sensors_get_value(handle.chip, handle.subfeatureNumber, &value) != 0)
        return std::nullopt;
    return value;
}

[[nodiscard]] QByteArray featureLabel(const sensors_chip_name* chip, const sensors_feature* feat) {
    char* raw = sensors_get_label(chip, feat);
    if (!raw)
        return {};
    QByteArray out(raw);
    std::free(raw);
    return out;
}

enum class GpuTempKind : std::uint8_t {
    None,
    Primary,
    Fallback,
};

// Indexed tempN labels and the vendor die labels are the reading we want,
// junction/mem only stand in when no primary sensor exists
GpuTempKind classifyGpuTempLabel(const QByteArray& label) {
    const auto tempIndexed = label.startsWith(QByteArrayView("temp")) && label.size() > 4 &&
                             std::isdigit(static_cast<unsigned char>(label[4]));
    if (tempIndexed || label == QByteArrayView("GPU core") || label == QByteArrayView("edge"))
        return GpuTempKind::Primary;
    if (label == QByteArrayView("junction") || label == QByteArrayView("mem"))
        return GpuTempKind::Fallback;

    return GpuTempKind::None;
}

void cacheHandles() {
    auto& handles = cachedHandles();
    int chipNr = 0;
    while (const auto* chip = sensors_get_detected_chips(nullptr, &chipNr)) {
        const bool isPci = chip->bus.type == SENSORS_BUS_TYPE_PCI;
        int featNr = 0;
        while (const auto* feat = sensors_get_features(chip, &featNr)) {
            if (feat->type != SENSORS_FEATURE_TEMP)
                continue;

            const auto* sf = sensors_get_subfeature(chip, feat, SENSORS_SUBFEATURE_TEMP_INPUT);
            if (!sf)
                continue;

            const auto label = featureLabel(chip, feat);
            if (label.isEmpty())
                continue;

            const TempHandle handle{ .chip = chip, .subfeatureNumber = sf->number };

            if (label.startsWith(QByteArrayView("Package id ")) || label == QByteArrayView("Tdie"))
                handles.cpuPrimary.push_back(handle);
            else if (label == QByteArrayView("Tctl"))
                handles.cpuFallback.push_back(handle);

            if (isPci) {
                const auto kind = classifyGpuTempLabel(label);
                if (kind == GpuTempKind::Primary)
                    handles.gpuPrimary.push_back(handle);
                else if (kind == GpuTempKind::Fallback)
                    handles.gpuFallback.push_back(handle);
            }
        }
    }
}

void doInit() {
    if (sensors_init(nullptr) != 0) {
        qCWarning(lcSensorsLib, "sensors_init failed");
        g_initOk.store(false, std::memory_order_release);
        return;
    }
    cacheHandles();
    g_initOk.store(true, std::memory_order_release);
    std::atexit([] {
        if (g_initOk.exchange(false, std::memory_order_acq_rel)) {
            auto& handles = cachedHandles();
            handles.cpuPrimary.clear();
            handles.cpuFallback.clear();
            handles.gpuPrimary.clear();
            handles.gpuFallback.clear();
            sensors_cleanup();
        }
    });
}

[[nodiscard]] std::optional<double> readAverage(const std::vector<TempHandle>& handles) {
    double sum = 0.0;
    int count = 0;
    for (const auto& handle : handles) {
        if (const auto v = readTempHandle(handle)) {
            sum += *v;
            ++count;
        }
    }
    return count > 0 ? std::optional<double>(sum / count) : std::nullopt;
}

void ensureInit() {
    std::call_once(g_initFlag, doInit);
}

} // namespace

std::optional<double> cpuPackageTemp() {
    ensureInit();
    if (!g_initOk.load(std::memory_order_acquire))
        return std::nullopt;

    const auto& handles = cachedHandles();
    std::optional<double> result;
    for (const auto& handle : handles.cpuPrimary) {
        if (const auto v = readTempHandle(handle))
            result = v;
    }
    if (result.has_value())
        return result;

    for (const auto& handle : handles.cpuFallback) {
        if (const auto v = readTempHandle(handle))
            result = v;
    }
    return result;
}

std::optional<double> gpuPciAverageTemp() {
    ensureInit();
    if (!g_initOk.load(std::memory_order_acquire))
        return std::nullopt;

    const auto& handles = cachedHandles();
    if (const auto avg = readAverage(handles.gpuPrimary))
        return avg;
    return readAverage(handles.gpuFallback);
}

} // namespace caelestia::shell::services::sensorslib
