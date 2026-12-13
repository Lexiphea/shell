#pragma once

#include <qcryptographichash.h>
#include <qdir.h>
#include <qimage.h>
#include <qtemporaryfile.h>

namespace caelestia::shell {

// Notification IDs and source URLs change even when the rendered icon is identical.
inline QString cacheGrab(const QImage& image, const QString& directory) {
    if (image.isNull())
        return {};

    const auto pixels = QByteArrayView(reinterpret_cast<const char*>(image.constBits()), image.sizeInBytes());
    const auto hash = QCryptographicHash::hash(pixels, QCryptographicHash::Sha256).toHex();
    const QString path = directory + QStringLiteral("%1x%2-%3-%4.png")
                                         .arg(image.width())
                                         .arg(image.height())
                                         .arg(image.format())
                                         .arg(QString::fromLatin1(hash));
    if (QFile::exists(path))
        return path;

    // Publish only complete PNGs. A racing writer may already have published the same pixels.
    QTemporaryFile file(path);
    if (!QDir().mkpath(directory) || !file.open() || !image.save(&file, "PNG") || !file.flush())
        return {};
    if (!file.rename(path))
        return QFile::exists(path) ? path : QString();
    file.setAutoRemove(false);
    return path;
}

} // namespace caelestia::shell
