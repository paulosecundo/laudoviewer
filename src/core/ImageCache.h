#pragma once
#include <QHash>
#include <QMutex>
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
    void remove(const QString& path);   // a imagem mudou: a próxima leitura busca de novo

    // Só o que já está na memória (não lê o disco); nullptr se não estiver
    ImagePtr peek(const ImageRef& ref);

    // Pré-carrega a série em segundo plano, a partir da imagem atual (para fora). Cada 'owner' (ex.: um quadro) tem
    // o seu pré-carregamento: um pedido novo do mesmo dono substitui o anterior, sem parar o dos outros quadros
    // (rolagem sincronizada com várias séries). Cada pedido usa no máximo um terço da memória do cache e pode
    // expulsar as imagens usadas há mais tempo.
    void prefetch(const SeriesPtr& series, int startIndex, const void* owner = nullptr);
    void cancelPrefetch(const void* owner);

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
    QHash<const void*, int> m_prefetchGeneration;   // protegido por m_mutex
    int m_prefetchCounter = 0;
    bool prefetchCurrent(const void* owner, int gen) const;
};
