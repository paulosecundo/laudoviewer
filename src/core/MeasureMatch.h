#pragma once
#include <QString>
#include <QStringList>
#include <QVector>
#include <vector>
#include "Vec3.h"

// Medidas com o mesmo nome entre exames do mesmo paciente: as medidas com diâmetro de cada exame ficam gravadas
// (nome, valor e posição no paciente). Ao medir no controle, a medida mais próxima do exame anterior (depois do
// deslocamento do alinhamento, se houver) é sugerida como a mesma lesão, com o valor anterior e a variação.
namespace mmatch {

struct Record {
    quint64 seq = 0;               // ordem de criação na sessão (identifica a medida enquanto o exame está aberto)
    QString name;                  // ex.: "Lesão 1" (vazio = sem nome)
    int type = 0;                  // ferramenta (Tool)
    std::vector<double> diametersMm;
    QString summary;               // texto da medida
    QString context;               // ex.: "S2 Im 12"
    QString series;                // descrição da série
    bool hasCenter = false;
    Vec3 center;                   // centro da medida (coordenadas do paciente, mm)
};

struct StudyRecords {
    QString studyUid, patientKey;
    QString studyDate;             // AAAAMMDD
    QString description;
    QVector<Record> records;
};

QString storagePath();   // AppData/medidas_exames.json
// Identificação do paciente para achar os exames anteriores (ID; sem ID, nome + nascimento)
QString patientKey(const QString& id, const QString& name, const QString& birthDate);

bool save(const StudyRecords& study);           // substitui o exame (mantém os 500 mais recentes)
StudyRecords load(const QString& studyUid);     // vazio se não houver
// Exames anteriores do paciente com medidas, do mais recente para o mais antigo. beforeDate (AAAAMMDD) vazio = todos.
QVector<StudyRecords> priorStudies(const QString& patientKey, const QString& beforeDate, const QString& excludeUid);
// Muda o nome de uma medida gravada (identificada pelo índice) de um exame
bool renameRecord(const QString& studyUid, int index, const QString& name);

struct Candidate {
    int index = -1;               // em prior.records
    double distanceMm = 0;
};
// Medidas do anterior perto da atual (até maxDistanceMm), da mais provável para a menos. shift = vetor somado à
// posição atual para cair no anterior (alinhamento pela anatomia). Tipos diferentes contam como 10 mm mais longe.
QVector<Candidate> candidates(const Record& current, const StudyRecords& prior, const Vec3& shift = {},
                              double maxDistanceMm = 30);

// Próximo nome livre "Lesão N"
QString nextName(const QStringList& used);
double largestDiameter(const Record& r);
// Variação do maior diâmetro (%), 0 se faltar valor
double changePercent(const Record& current, const Record& prior);
// "anterior 12,0 mm em 01/06/2026; +25,0%"
QString priorText(const Record& current, const Record& prior, const QString& priorDate);

} // namespace mmatch
