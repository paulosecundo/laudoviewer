#include "ImageCache.h"
#include "DerivedImages.h"
#include "Mpr.h"
#include "CurvedMpr.h"

#include <QMutexLocker>
#include <QSet>
#include <QThread>
#include <QThreadPool>
#include <algorithm>
#include <QtConcurrent/QtConcurrentRun>
#include <cstdlib>

ImageCache& ImageCache::instance()
{
    static ImageCache cache;
    return cache;
}

ImagePtr ImageCache::get(const ImageRef& ref, QString* error)
{
    auto frames = getFile(ref.filePath, error);
    if (!frames || frames->empty())
        return nullptr;
    const size_t idx = std::min<size_t>(static_cast<size_t>(std::max(0, ref.frame)), frames->size() - 1);
    return (*frames)[idx];
}

bool ImageCache::contains(const QString& path) const
{
    QMutexLocker lock(&m_mutex);
    return m_entries.contains(path);
}

std::shared_ptr<FrameList> ImageCache::getFile(const QString& path, QString* error)
{
    {
        QMutexLocker lock(&m_mutex);
        auto it = m_entries.find(path);
        if (it != m_entries.end()) {
            it->lastUse = ++m_tick;
            return it->frames;
        }
    }
    // Decodifica fora do lock (pode ser demorado)
    auto frames = mpr::isVirtualPath(path)       ? mpr::render(path, error)
                  : cpr::isVirtualPath(path)     ? cpr::render(path, error)
                  : derived::isDerivedPath(path) ? derived::load(path, error)
                                                 : ImageLoader::loadFile(path, error);
    if (!frames)
        return nullptr;

    QMutexLocker lock(&m_mutex);
    auto it = m_entries.find(path);
    if (it != m_entries.end()) // outra thread carregou ao mesmo tempo
        return it->frames;
    Entry e;
    e.frames = frames;
    for (const auto& f : *frames)
        e.bytes += f->byteSize();
    e.lastUse = ++m_tick;
    m_total += e.bytes;
    m_entries.insert(path, e);
    evictIfNeeded();
    return frames;
}

void ImageCache::evictIfNeeded()
{
    while (m_total > m_budget && m_entries.size() > 1) {
        auto oldest = m_entries.end();
        for (auto it = m_entries.begin(); it != m_entries.end(); ++it)
            if (oldest == m_entries.end() || it->lastUse < oldest->lastUse)
                oldest = it;
        if (oldest == m_entries.end() || oldest->lastUse == m_tick)
            break;
        m_total -= oldest->bytes;
        m_entries.erase(oldest);
    }
}

void ImageCache::setBudgetBytes(size_t bytes)
{
    QMutexLocker lock(&m_mutex);
    m_budget = bytes;
    evictIfNeeded();
}

size_t ImageCache::usedBytes() const
{
    QMutexLocker lock(&m_mutex);
    return m_total;
}

void ImageCache::clear()
{
    QMutexLocker lock(&m_mutex);
    m_entries.clear();
    m_total = 0;
}

void ImageCache::remove(const QString& path)
{
    QMutexLocker lock(&m_mutex);
    const auto it = m_entries.find(path);
    if (it == m_entries.end())
        return;
    m_total -= it->bytes;
    m_entries.erase(it);
}

ImagePtr ImageCache::peek(const ImageRef& ref)
{
    QMutexLocker lock(&m_mutex);
    auto it = m_entries.find(ref.filePath);
    if (it == m_entries.end() || !it->frames || it->frames->empty())
        return nullptr;
    it->lastUse = ++m_tick;
    const size_t idx = std::min<size_t>(static_cast<size_t>(std::max(0, ref.frame)), it->frames->size() - 1);
    return (*it->frames)[idx];
}

bool ImageCache::prefetchCurrent(const void* owner, int gen) const
{
    QMutexLocker lock(&m_mutex);
    return m_prefetchGeneration.value(owner, -1) == gen;
}

void ImageCache::cancelPrefetch(const void* owner)
{
    QMutexLocker lock(&m_mutex);
    m_prefetchGeneration[owner] = ++m_prefetchCounter;
}

namespace {
// Pool próprio do pré-carregamento: não ocupa o pool global, usado para ler a imagem pedida na hora
QThreadPool& prefetchPool()
{
    static QThreadPool* pool = [] {
        auto* p = new QThreadPool;
        p->setMaxThreadCount(std::max(2, QThread::idealThreadCount() - 1));
        return p;
    }();
    return *pool;
}
} // namespace

void ImageCache::prefetch(const SeriesPtr& series, int startIndex, const void* owner)
{
    if (!series || series->images.empty())
        return;
    int gen;
    {
        QMutexLocker lock(&m_mutex);
        gen = ++m_prefetchCounter;
        m_prefetchGeneration[owner] = gen;
    }
    (void)QtConcurrent::run(&prefetchPool(), [this, series, startIndex, gen, owner]() {
        const int n = static_cast<int>(series->images.size());
        QSet<QString> done;
        size_t bytes = 0;
        for (int d = 0; d < n; ++d) {
            for (int sign : {1, -1}) {
                if (d == 0 && sign < 0)
                    continue;
                if (!prefetchCurrent(owner, gen))
                    return; // pedido mais novo do mesmo dono substituiu este
                const int i = startIndex + sign * d;
                if (i < 0 || i >= n)
                    continue;
                const QString& path = series->images[i].filePath;
                if (done.contains(path))
                    continue;
                done.insert(path);
                if (bytes > budgetBytes() / 3)
                    return; // não expulsa as imagens que este pedido acabou de carregar
                if (auto frames = getFile(path, nullptr))
                    for (const auto& f : *frames)
                        bytes += f->byteSize();
            }
        }
    });
}
