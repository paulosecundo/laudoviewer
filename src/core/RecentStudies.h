#pragma once
#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QVector>

// Exames abertos recentemente (tela inicial). Guardados nas preferências do usuário, do mais recente para o mais
// antigo, sem repetir o mesmo exame.
namespace recent {

struct Entry {
    QStringList paths;       // o que reabrir (pasta, .zip ou arquivos)
    QString studyUid;
    QString patientName;
    QString modalities;      // "CT", "MR/PT"
    QString description;
    QString studyDate;       // AAAAMMDD (DICOM)
    int images = 0;
    QDateTime openedAt;
};

constexpr int kMaxEntries = 12;

QVector<Entry> load();
void save(const QVector<Entry>& entries);
// Põe no topo (substitui o mesmo exame ou os mesmos caminhos) e guarda
void add(const Entry& e);
void remove(int index);
void clear();

// Muitos arquivos (ex.: exame aberto do banco): guarda a pasta comum a todos, que reabre o mesmo exame
QStringList compactPaths(const QStringList& paths, int maxPaths = 20);
// Algum dos caminhos ainda existe (o CD pode ter saído da unidade)
bool available(const Entry& e);

} // namespace recent
