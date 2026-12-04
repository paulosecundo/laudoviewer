#pragma once
#include <QStringList>
#include <atomic>
#include <functional>
#include <vector>
#include "DicomModel.h"

struct IndexResult {
    std::vector<StudyPtr> studies;
    int filesScanned = 0;
    int dicomImages = 0;
    QStringList warnings;   // ex.: zip danificado
};

// Varre pastas/arquivos, lê apenas o cabeçalho DICOM e agrupa em estudos e séries.
class DicomIndexer {
public:
    // Arquivos .zip (escolhidos ou dentro das pastas) são extraídos para uma pasta temporária e entram na lista.
    // warnings: problemas com os zips; fromZip: algum arquivo veio de zip (temporário).
    // onFile: chamado a cada arquivo encontrado ou extraído, na ordem
    static QStringList collectFiles(const QStringList& paths, QStringList* warnings = nullptr, bool* fromZip = nullptr,
                                    std::atomic<bool>* cancel = nullptr,
                                    const std::function<void(const QString&)>& onFile = {});
    // partial: chamado a cada intervalMs (na thread do indexador) com uma cópia ordenada do que já foi lido, para a
    // interface mostrar o exame enquanto a leitura continua. Não é chamado se a leitura terminar antes do 1º intervalo.
    using PartialFn = std::function<void(std::vector<StudyPtr>)>;
    static IndexResult index(const QStringList& files,
                             std::atomic<int>* progress = nullptr,
                             std::atomic<bool>* cancel = nullptr,
                             const PartialFn& partial = {}, int intervalMs = 400);
    // Versão em fluxo: next() entrega o próximo arquivo (pode esperar por ele) e devolve false no fim. Assim a
    // leitura dos cabeçalhos acompanha a varredura das pastas e a extração do zip.
    using NextFileFn = std::function<bool(QString* path)>;
    static IndexResult index(const NextFileFn& next,
                             std::atomic<int>* progress = nullptr,
                             std::atomic<bool>* cancel = nullptr,
                             const PartialFn& partial = {}, int intervalMs = 400);
    // Separa, ordena as imagens e as séries e põe os estudos do mais recente para o mais antigo
    static void finalize(std::vector<StudyPtr>& studies);
    // Ordena as imagens de uma série pela posição anatômica.
    static void sortSeries(SeriesInfo& series);
    // Separa séries com várias imagens por posição (valores de b, fases dinâmicas) em sub-séries.
    static void splitRepeatedPositions(StudyInfo& study);
};
