#pragma once
#include <QHash>
#include <QMutex>
#include <atomic>
#include "DicomModel.h"
#include "ImageLoader.h"

// Cache LRU de imagens decodificadas, compartilhado por todos os viewports (thread-safe).
class ImageCache {
public:
    static ImageCache& instance();

    ImagePtr get(const ImageRef& ref, QString* error = nullptr);
    bool contains(const QString& path) const;
    void setBudgetBytes(size_t bytes);
    size_t budgetBytes() const { return m_budget; }
    size_t usedBytes() const;
    void clear();

    // Pré-carrega a série em segundo plano, a partir da imagem atual (para fora).
    void prefetch(const SeriesPtr& series, int startIndex);

private:
    ImageCache() = default;
    std::shared_ptr<FrameList> getFile(const QString& path, QString* error);
    void evictIfNeeded();

    struct Entry {
        std::shared_ptr<FrameList> frames;
        size_t bytes = 0;
        quint64 lastUse = 0;
    };
    mutable QMutex m_mutex;
    QHash<QString, Entry> m_entries;
    size_t m_total = 0;
    quint64 m_tick = 0;
    size_t m_budget = size_t(2) * 1024 * 1024 * 1024; // 2 GB
    std::atomic<int> m_prefetchGeneration{0};
};
