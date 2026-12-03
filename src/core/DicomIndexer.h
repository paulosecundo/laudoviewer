#pragma once
#include <QStringList>
#include <atomic>
#include <vector>
#include "DicomModel.h"

struct IndexResult {
    std::vector<StudyPtr> studies;
    int filesScanned = 0;
    int dicomImages = 0;
};

// Varre pastas/arquivos, lê apenas o cabeçalho DICOM e agrupa em estudos e séries.
class DicomIndexer {
public:
    static QStringList collectFiles(const QStringList& paths);
    static IndexResult index(const QStringList& files,
                             std::atomic<int>* progress = nullptr,
                             std::atomic<bool>* cancel = nullptr);
    // Ordena as imagens de uma série pela posição anatômica.
    static void sortSeries(SeriesInfo& series);
    // Separa séries com várias imagens por posição (valores de b, fases dinâmicas) em sub-séries.
    static void splitRepeatedPositions(StudyInfo& study);
};
