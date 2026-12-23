#include "memory.hpp"

#include <qbytearrayview.h>
#include <qfile.h>

#include <charconv>
#include <system_error>

namespace caelestia::shell::services {

using Qt::StringLiterals::operator""_s;

namespace {

bool parseMeminfoValue(QByteArrayView line, QByteArrayView prefix, quint64& out) {
    if (!line.startsWith(prefix))
        return false;

    const char* pos = line.constData() + prefix.size();
    const char* const end = line.constData() + line.size();
    while (pos < end && (*pos == ' ' || *pos == '\t'))
        ++pos;

    unsigned long long value = 0;
    const auto [next, ec] = std::from_chars(pos, end, value);
    if (ec != std::errc{})
        return false;

    out = static_cast<quint64>(value);
    return true;
}

} // namespace

Memory::Memory(QObject* parent)
    : TickingService(parent) {}

qreal Memory::used() const {
    return static_cast<qreal>(m_used);
}

qreal Memory::total() const {
    return static_cast<qreal>(m_total);
}

qreal Memory::percentage() const {
    return m_total > 0 ? used() / total() : 0.0;
}

void Memory::tick() {
    QFile f(u"/proc/meminfo"_s);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }

    quint64 totalKib = 0;
    quint64 availKib = 0;
    bool foundTotal = false;
    bool foundAvail = false;

    char buf[128];
    while (!(foundTotal && foundAvail)) {
        const qint64 n = f.readLine(buf, sizeof(buf));
        if (n <= 0)
            break;

        const QByteArrayView line(buf, static_cast<qsizetype>(n));
        if (!foundTotal && parseMeminfoValue(line, QByteArrayView("MemTotal:"), totalKib))
            foundTotal = true;
        else if (!foundAvail && parseMeminfoValue(line, QByteArrayView("MemAvailable:"), availKib))
            foundAvail = true;
    }
    f.close();

    if (!foundTotal || !foundAvail || totalKib == 0) {
        return;
    }
    const quint64 usedKib = totalKib > availKib ? totalKib - availKib : 0;

    if (totalKib == m_total && usedKib == m_used) {
        return;
    }
    m_total = totalKib;
    m_used = usedKib;
    emit changed();
}

} // namespace caelestia::shell::services
