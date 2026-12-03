#pragma once
#include <QString>
#include <QStringList>
#include <atomic>

// Exporta cópias anonimizadas (ensino, discussão de casos). Os originais não são alterados.
// Atenção: texto gravado nos pixels (comum em ultrassom e capturas de tela) NÃO é removido.
namespace anonymize {

struct Options {
    QString patientName = QStringLiteral("ANONIMO");
    QString patientId = QStringLiteral("ANON");
    bool keepDates = true;        // datas do exame (úteis para comparação); a data de nascimento sempre sai
    bool newUids = true;          // novos UIDs (mantidos consistentes entre os arquivos exportados)
    bool removePrivateTags = true;
};

struct Result {
    int written = 0, failed = 0;
    QStringList errors;
};

// Grava em outDir/S0002/IM0001.dcm etc.
Result anonymizeFiles(const QStringList& files, const QString& outDir, const Options& options,
                      std::atomic<int>* progress = nullptr);

} // namespace anonymize
