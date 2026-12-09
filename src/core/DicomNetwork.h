#pragma once
#include <QMutex>
#include <QSemaphore>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>
#include <vector>

#include "Settings.h"
#include "StudyDatabase.h"

// Rede DICOM: teste de conexão (C-ECHO), consulta (C-FIND), baixar (C-MOVE ou C-GET) e recebimento (C-STORE SCP).
namespace dicomnet {

struct RetrieveProgress {
    std::atomic<int> completed{0}, remaining{-1}, failed{0}, warning{0};
    std::atomic<bool> cancel{false};
};

// Testa a conexão com a estação remota. Retorna true se ela respondeu ao C-ECHO.
bool echo(const QString& localAe, const DicomNode& node, QString* error = nullptr, int timeoutSec = 10);

// Consulta estudos no PACS (Study Root). Nome com * ou partes separadas por espaço.
std::vector<StudyRow> findStudies(const QString& localAe, const DicomNode& node, const StudyQuery& query,
                                  QString* error = nullptr);

// Baixa um estudo. C-MOVE: o PACS envia para localAe (o servidor de recebimento precisa estar ligado e esta
// estação cadastrada no PACS). C-GET: as imagens chegam pela mesma conexão e são gravadas em db.
bool retrieveStudy(const QString& localAe, const DicomNode& node, const QString& studyUid, StudyDatabase* db,
                   RetrieveProgress* progress = nullptr, QString* error = nullptr);

// Envia arquivos para a estação (C-STORE). progress->completed/remaining acompanham o envio; failed conta recusas.
// Retorna true se todos foram aceitos.
bool sendFiles(const QString& localAe, const DicomNode& node, const QStringList& files,
               RetrieveProgress* progress = nullptr, QString* error = nullptr);

// Estudos anteriores do mesmo paciente no PACS (mesmo ID), mais recentes primeiro, sem o próprio estudo.
std::vector<StudyRow> findPriorStudies(const QString& localAe, const DicomNode& node, const QString& patientId,
                                       const QString& excludeStudyUid, const QString& beforeDate,
                                       QString* error = nullptr);

// Nomes dos formatos de transferência do C-GET, na ordem de DicomNode::transferSyntax
QStringList transferSyntaxNames();

// Sintaxes de transferência aceitas no recebimento (só as que o programa consegue abrir).
QStringList acceptedTransferSyntaxes();

// Endereços IPv4 deste computador na rede local (para cadastrar a estação no PACS)
QStringList localAddresses();

// Diagnóstico de um C-MOVE que falhou, pelo que o servidor de recebimento viu durante o download:
// conexões vindas do PACS, imagens gravadas e falhas ao gravar
struct ReceiverStats {
    int associations = 0, stored = 0, storeFailures = 0;
    QString lastStoreError;
};
QString moveDiagnosis(const ReceiverStats& before, const ReceiverStats& after, const QString& localAe, int port);

} // namespace dicomnet

// Servidor de recebimento (C-STORE SCP + C-ECHO). Grava cada imagem recebida no banco local.
class StoreServer : public QThread {
    Q_OBJECT
public:
    explicit StoreServer(StudyDatabase* db, QObject* parent = nullptr);
    ~StoreServer() override;

    // Abre a porta e começa a escutar. Retorna false (com a mensagem) se a porta não abriu.
    bool startServer(const QString& aeTitle, int port, QString* error = nullptr);
    void stopServer();
    bool isListening() const { return isRunning() && m_listening; }
    QString aeTitle() const { return m_ae; }
    int port() const { return m_port; }
    dicomnet::ReceiverStats stats() const;   // contadores desde que o programa abriu

signals:
    void instanceStored(const QString& studyUid, const QString& patientName);
    // Fim de uma conexão: estudos que receberam imagens, total de imagens e quem enviou
    void associationFinished(const QStringList& studyUids, int images, const QString& callingAe);

protected:
    void run() override;

private:
    friend class LaudoStoreSCP;
    StudyDatabase* m_db;
    QString m_ae;
    int m_port = 0;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_listening{false};
    QSemaphore m_started;
    std::atomic<int> m_associations{0}, m_stored{0}, m_storeFailures{0};
    mutable QMutex m_errorMutex;
    QString m_lastStoreError;
    QString m_startError;
};
