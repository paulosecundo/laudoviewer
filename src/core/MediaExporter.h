#pragma once
#include <QString>
#include <QStringList>
#include <atomic>

// Exporta exames para CD/DVD/pendrive no padrão DICOM (PS3.10/PS3.11): pasta DICOM com nomes de até 8
// caracteres, arquivo DICOMDIR e, opcionalmente, uma cópia do visualizador com um atalho para abrir os exames.
namespace media {

struct Options {
    QString viewerDir;          // pasta com o LaudoViewer.exe e as DLLs; vazio = não copia o visualizador
    QString fileSetId = QStringLiteral("LAUDOVIEWER");
};

struct Result {
    int files = 0, failed = 0;
    qint64 bytes = 0;
    QString dicomDir;           // caminho do DICOMDIR criado (vazio se falhou)
    QStringList errors;
};

// outDir é a raiz do disco (ou a pasta que será gravada no CD). Precisa estar vazia ou sem pasta DICOM.
Result exportFiles(const QStringList& files, const QString& outDir, const Options& options,
                   std::atomic<int>* progress = nullptr);

// Tamanho total dos arquivos (para avisar se não cabe num CD de 700 MB)
qint64 totalSize(const QStringList& files);

} // namespace media
