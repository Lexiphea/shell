#include "cutils.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qmetaobject.h>
#include <qqmlengine.h>
#include <qquickitemgrabresult.h>
#include <qquickwindow.h>
#include <qregularexpression.h>
#include <qtconcurrentrun.h>

#include <dlfcn.h>

#include <string>

#include "util/metaenum.hpp"
#include "cachedgrab.hpp"

namespace {

Q_LOGGING_CATEGORY(lcCUtils, "caelestia.cutils", QtInfoMsg)

constexpr int k_trimDelayMs = 10000;

// jemalloc's control interface, or null if the shell isn't running on jemalloc (Quickshell links it)
using Mallctl = int (*)(const char*, void*, size_t*, void*, size_t);

Mallctl mallctlFn() {
    static const auto k_fn = reinterpret_cast<Mallctl>(dlsym(RTLD_DEFAULT, "mallctl"));
    return k_fn;
}

// jemalloc keeps freed pages for 10s and only returns them when something allocates again, so the memory a closed
// panel freed stays resident while the shell sits idle. A background thread returns them after 1s instead. Set at
// load rather than through MALLOC_CONF, which the service owns
void tuneJemalloc() {
    const auto mallctl = mallctlFn();
    if (!mallctl) {
        return;
    }

    ssize_t dirtyDecay = 1000;
    ssize_t muzzyDecay = 0;
    if (mallctl("arenas.dirty_decay_ms", nullptr, nullptr, &dirtyDecay, sizeof(dirtyDecay)) != 0) {
        qCWarning(lcCUtils) << "Unable to set jemalloc's dirty page decay";
    }
    mallctl("arenas.muzzy_decay_ms", nullptr, nullptr, &muzzyDecay, sizeof(muzzyDecay));
    // That's only the default for new arenas, so set the existing ones too. Ones not yet created fail, and get it then
    unsigned narenas = 0;
    size_t size = sizeof(narenas);
    if (mallctl("arenas.narenas", &narenas, &size, nullptr, 0) == 0) {
        for (unsigned i = 0; i < narenas; ++i) {
            const auto dirtyName = "arena." + std::to_string(i) + ".dirty_decay_ms";
            mallctl(dirtyName.c_str(), nullptr, nullptr, &dirtyDecay, sizeof(dirtyDecay));
            const auto muzzyName = "arena." + std::to_string(i) + ".muzzy_decay_ms";
            mallctl(muzzyName.c_str(), nullptr, nullptr, &muzzyDecay, sizeof(muzzyDecay));
        }
    }

    // One background thread is plenty for the shell and avoids spawning one per arena
    size_t maxBg = 1;
    mallctl("max_background_threads", nullptr, nullptr, &maxBg, sizeof(maxBg));

    bool enable = true;
    if (mallctl("background_thread", nullptr, nullptr, &enable, sizeof(enable)) != 0) {
        qCWarning(lcCUtils) << "Unable to start jemalloc's background thread";
    }
}

Q_CONSTRUCTOR_FUNCTION(tuneJemalloc)

} // namespace

namespace caelestia::shell {

CUtils::CUtils(QObject* parent)
    : QObject(parent) {
    m_trimTimer.setSingleShot(true);
    m_trimTimer.setInterval(k_trimDelayMs);
    connect(&m_trimTimer, &QTimer::timeout, this, [this] {
        trimMemory(std::exchange(m_trimComponents, false));
    });
}

void CUtils::setPanelsActive(bool active) {
    m_panelsActive = active;
    if (active)
        m_trimTimer.stop();
    else
        scheduleTrim();
}

void CUtils::scheduleTrim(bool trimComponents) {
    m_trimComponents |= trimComponents;
    if (!m_panelsActive)
        m_trimTimer.start();
}

void CUtils::trimMemory(bool trimComponents) {
    if (auto* engine = qmlEngine(this)) {
        engine->collectGarbage(); // First, as it releases what keeps unused components alive
        if (trimComponents) {
            engine->trimComponentCache();
        }
    }
    if (const auto mallctl = mallctlFn()) {
        // Only the owning thread can flush this cache. Leave page reclamation
        // to jemalloc's background thread so the next frame needn't wait for it.
        mallctl("thread.tcache.flush", nullptr, nullptr, nullptr, 0);
    }
}

void CUtils::dependency(const QVariant& value) {
    Q_UNUSED(value);
}

void CUtils::saveItem(QQuickItem* target, const QUrl& path, const QJSValue& onSaved, const QJSValue& onFailed) {
    this->saveItem(target, path, QRect(), onSaved, onFailed);
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void CUtils::saveItem(
    QQuickItem* target, const QUrl& path, const QRect& rect, const QJSValue& onSaved, const QJSValue& onFailed) {
    if (!target) {
        qCWarning(lcCUtils) << "saveItem: a target is required";
        return;
    }

    if (!path.isLocalFile()) {
        qCWarning(lcCUtils) << "saveItem:" << path << "is not a local file";
        return;
    }

    if (!target->window()) {
        qCWarning(lcCUtils) << "saveItem: unable to save target" << target << "without a window";
        return;
    }

    auto scaledRect = rect;
    const auto scale = target->window()->devicePixelRatio();
    if (rect.isValid() && !qFuzzyCompare(scale + 1.0, 2.0)) {
        scaledRect =
            QRectF(rect.left() * scale, rect.top() * scale, rect.width() * scale, rect.height() * scale).toRect();
    }

    const auto grabResult = target->grabToImage();
    if (!grabResult) {
        qCWarning(lcCUtils) << "saveItem: failed to grab" << target;
        return;
    }

    QObject::connect(
        grabResult.data(), &QQuickItemGrabResult::ready, this,
        [grabResult, scaledRect, path, onSaved, onFailed, this] {
            QtConcurrent::run([image = grabResult->image(), scaledRect, file = path.toLocalFile()] {
                const auto img = scaledRect.isValid() ? image.copy(scaledRect) : image;
                if (file.endsWith(u'/'))
                    return cacheGrab(img, file);
                const auto parent = QFileInfo(file).absolutePath();
                return QDir().mkpath(parent) && img.save(file) ? file : QString();
            }).then(this, [path, onSaved, onFailed](const QString& saved) {
                const auto* cb = saved.isEmpty() ? &onFailed : &onSaved;
                if (saved.isEmpty())
                    qCWarning(lcCUtils) << "saveItem: failed to save" << path;

                if (cb->isCallable())
                    cb->call({ saved.isEmpty() ? path.toLocalFile() : saved });
            });
        },
        Qt::SingleShotConnection);
}

bool CUtils::copyFile(const QUrl& source, const QUrl& target, bool overwrite) {
    if (!source.isLocalFile()) {
        qCWarning(lcCUtils) << "copyFile: source" << source << "is not a local file";
        return false;
    }
    if (!target.isLocalFile()) {
        qCWarning(lcCUtils) << "copyFile: target" << target << "is not a local file";
        return false;
    }

    if (overwrite && QFile::exists(target.toLocalFile()) && !QFile::remove(target.toLocalFile())) {
        qCWarning(lcCUtils) << "copyFile: overwrite was specified but failed to remove" << target.toLocalFile();
        return false;
    }

    return QFile::copy(source.toLocalFile(), target.toLocalFile());
}

bool CUtils::deleteFile(const QUrl& path) {
    if (!path.isLocalFile()) {
        qCWarning(lcCUtils) << "deleteFile: path" << path << "is not a local file";
        return false;
    }

    return QFile::remove(path.toLocalFile());
}

QString CUtils::toLocalFile(const QUrl& url) {
    if (!url.isLocalFile()) {
        qCWarning(lcCUtils) << "toLocalFile: given url is not a local file" << url;
        return {};
    }

    return url.toLocalFile();
}

qreal CUtils::clamp(qreal value, qreal min, qreal max) {
    return qBound(min, value, max);
}

QString CUtils::enumToString(QObject* target, const QString& property, const QVariant& value) {
    if (!target) {
        qCWarning(lcCUtils) << "enumToString: a target is required";
        return {};
    }

    const auto* meta = target->metaObject();
    const auto index = meta->indexOfProperty(property.toUtf8().constData());
    if (index < 0) {
        qCWarning(lcCUtils) << "enumToString:" << target << "has no property" << property;
        return {};
    }

    const auto prop = meta->property(index);
    const auto metaEnum = prop.isEnumType() ? prop.enumerator() : util::metaEnumFor(prop.metaType());
    if (!metaEnum.isValid() || metaEnum.is64Bit()) {
        qCWarning(lcCUtils) << "enumToString: property" << property << "of" << target << "is not a supported enum";
        return {};
    }

    const auto val = value.isValid() ? value : prop.read(target);
    const auto* key = util::enumKeyFor(metaEnum, val);
    if (!key) {
        qCWarning(lcCUtils, "enumToString: no enumerator of %s::%s has the value %lld", metaEnum.scope(),
            metaEnum.name(), val.toLongLong());
        return {};
    }

    return QString::fromUtf8(key);
}

namespace {

// DFS over the visual item tree (childItems), returning the first descendant matching the predicate. Unlike
// QObject::findChild, this walks parentItem/childItems relationships so it traverses the QML visual hierarchy.
template <typename Predicate> QQuickItem* findChildDfs(QQuickItem* root, Predicate&& match) {
    const auto children = root->childItems();
    for (QQuickItem* const child : children) {
        if (match(child)) {
            return child;
        }
        if (QQuickItem* const found = findChildDfs(child, match)) {
            return found;
        }
    }
    return nullptr;
}

// DFS over the visual item tree, appending every descendant matching the predicate to out.
template <typename Predicate> void findChildrenDfs(QQuickItem* root, Predicate&& match, QList<QQuickItem*>& out) {
    const auto children = root->childItems();
    for (QQuickItem* const child : children) {
        if (match(child)) {
            out.append(child);
        }
        findChildrenDfs(child, match, out);
    }
}

} // namespace

QQuickItem* CUtils::findChild(QQuickItem* root, const QString& name) {
    if (!root) {
        return nullptr;
    }

    return findChildDfs(root, [&name](const QQuickItem* item) {
        return item->objectName() == name;
    });
}

QList<QQuickItem*> CUtils::findChildren(QQuickItem* root, const QString& name) {
    QList<QQuickItem*> children;
    if (root) {
        findChildrenDfs(
            root,
            [&name](const QQuickItem* item) {
                return item->objectName() == name;
            },
            children);
    }
    return children;
}

QList<QQuickItem*> CUtils::findChildrenMatching(QQuickItem* root, const QString& pattern) {
    QList<QQuickItem*> children;
    if (root) {
        const QRegularExpression re(pattern);
        findChildrenDfs(
            root,
            [&re](const QQuickItem* item) {
                return re.match(item->objectName()).hasMatch();
            },
            children);
    }
    return children;
}

#ifndef CAELESTIA_VERSION
#define CAELESTIA_VERSION ""
#endif

QString CUtils::version() {
    return QStringLiteral(CAELESTIA_VERSION);
}

QString CUtils::qtVersion() {
    return QStringLiteral(QT_VERSION_STR);
}

} // namespace caelestia::shell
