#include "DerivedImages.h"

#include <QHash>
#include <QMutex>

namespace {
QMutex s_mutex;
QHash<QString, ImagePtr> s_images;
quint64 s_next = 1;
} // namespace

QString derived::add(const ImagePtr& image)
{
    QMutexLocker lock(&s_mutex);
    const QString path = QStringLiteral("calc:%1").arg(s_next++);
    s_images.insert(path, image);
    return path;
}

ImagePtr derived::get(const QString& path)
{
    QMutexLocker lock(&s_mutex);
    return s_images.value(path);
}

void derived::replace(const QString& path, const ImagePtr& image)
{
    QMutexLocker lock(&s_mutex);
    s_images.insert(path, image);
}

bool derived::isDerivedPath(const QString& path)
{
    return path.startsWith(QLatin1String("calc:"));
}

std::shared_ptr<FrameList> derived::load(const QString& path, QString* error)
{
    const ImagePtr img = get(path);
    if (!img) {
        if (error)
            *error = QStringLiteral("Imagem calculada indisponível");
        return nullptr;
    }
    return std::make_shared<FrameList>(FrameList{img});
}
