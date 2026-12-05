#pragma once
#include <QSet>
#include <QDateTime>
#include <QDate>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <atomic>
#include <vector>

class DcmDataset;

// Linha da lista de estudos do banco local.
struct StudyRow {
    QString studyUid, patientName, patientId, birthDate, sex;
    QString studyDate, studyTime, description, accession, institution, modalities, source;
    int numSeries = 0, numImages = 0;
};

struct StudyQuery {
    QString patientName;     // parte do nome (sem diferenciar maiúsculas)
    QString patientId;
    QDate from, to;          // inválida = sem limite
    QString modality;        // vazio = todas
    QString text;            // procura em descrição / acesso
    int limit = 1000;
};

struct ImportResult {
    int imported = 0, skipped = 0, failed = 0;
    QStringList studyUids;   // estudos que receberam imagens novas
    QStringList errors;
};

// Banco local de exames (SQLite) + biblioteca de arquivos organizada por paciente/estudo/série.
// Thread-safe: cada thread usa sua própria conexão. Threads de trabalho devem chamar releaseThreadConnection()
// antes de terminar.
class StudyDatabase {
public:
    explicit StudyDatabase(const QString& libraryDir);
    ~StudyDatabase();

    bool open(QString* error = nullptr);
    QString libraryDir() const { return m_libraryDir; }
    QString databasePath() const;
    void releaseThreadConnection();

    // Importa arquivos DICOM. copy=true copia para a biblioteca; false apenas referencia o local atual.
    ImportResult importFiles(const QStringList& files, bool copy, std::atomic<int>* progress = nullptr,
                             std::atomic<bool>* cancel = nullptr, const QString& source = QStringLiteral("importado"));
    // Grava um conjunto de dados recebido pela rede na biblioteca e registra. Retorna o caminho do arquivo.
    QString storeDataset(DcmDataset* dataset, const QString& source, QString* error = nullptr);

    std::vector<StudyRow> search(const StudyQuery& query) const;
    StudyRow study(const QString& studyUid) const;
    QStringList studyFiles(const QString& studyUid) const;    // caminhos absolutos
    int instanceCount(const QString& studyUid) const;
    bool hasInstance(const QString& sopUid) const;
    bool deleteStudy(const QString& studyUid, bool deleteFiles, QString* error = nullptr);
    // Limpeza automática: exames que entraram na biblioteca antes de limit (importados ou recebidos)
    QStringList studiesAddedBefore(const QDateTime& limit) const;
    // Apaga (com os arquivos copiados para a biblioteca) os exames com mais de days dias, menos os de keep.
    // Devolve quantos foram apagados.
    int deleteOlderThan(int days, const QSet<QString>& keep, std::atomic<bool>* cancel = nullptr);

    // Maiúsculas e sem acentos, para busca ("José" encontra "JOSE")
    static QString normalizeText(const QString& s);
    // Caminho relativo na biblioteca: PACIENTE_ID/AAAAMMDD_xxxxxxxx/S0002/<SOP>.dcm
    static QString relativeStoragePath(DcmDataset* dataset);

private:
    QSqlDatabase db() const;
    bool registerInstance(DcmDataset* ds, const QString& storedPath, const QString& source, QString* error);
    void updateCounts(const QString& studyUid);
    QString toStored(const QString& absPath) const;    // relativo à biblioteca, se estiver dentro dela
    QString toAbsolute(const QString& stored) const;

    QString m_libraryDir;
    QString m_connPrefix;
};
