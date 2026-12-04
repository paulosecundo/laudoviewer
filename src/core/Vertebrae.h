#pragma once
#include <QString>
#include <QStringList>
#include <vector>
#include "Vec3.h"

// Contador de vértebras (TC/RM): rótulos C1–C7, T1–T12, L1–L5, S1 marcados com cliques sucessivos (cada clique
// recebe o rótulo seguinte, descendo ou subindo). Os rótulos ficam em coordenadas do paciente, por estudo, e aparecem
// em todos os planos (sagital/coronal: perto do corte; axial: rótulo do nível mais próximo).
namespace vertebra {

struct Label {
    QString name;       // "L3"
    Vec3 pos;           // centro do corpo vertebral (mm, coordenadas do paciente)
    QString studyUid;
};

// Sequência completa, do crânio para os pés
const QStringList& sequence();
int indexOf(const QString& name);   // -1 se não existir (aceita minúsculas)
// Próximo rótulo a partir de 'name' (direction +1 = descendo para os pés, −1 = subindo); vazio no fim da coluna
QString next(const QString& name, int direction);

// Rótulos marcados (sessão)
std::vector<Label>& labels();
// Marca um rótulo no estudo: o nome é o seguinte ao último marcado nesse estudo (ou 'start' se for o primeiro).
// Se o nome já existir no estudo, o anterior é substituído. Devolve o rótulo criado.
Label add(const QString& studyUid, const Vec3& pos, const QString& start, int direction);
// Marca com um nome escolhido (substitui o mesmo nome no estudo)
Label addNamed(const QString& studyUid, const Vec3& pos, const QString& name);
// Remove o rótulo mais próximo de pos (até maxDistMm) no estudo; true se removeu
bool removeNear(const QString& studyUid, const Vec3& pos, double maxDistMm);
void removeLast(const QString& studyUid);
void clear(const QString& studyUid = QString());   // vazio = todos
std::vector<Label> forStudy(const QString& studyUid);

// Nível do ponto pela altura (eixo pés–cabeça do paciente): o rótulo cuja altura está mais próxima, até maxDistMm.
// Com dois rótulos em volta, escolhe o mais próximo; vazio se não houver nenhum perto.
QString levelAt(const std::vector<Label>& labels, const Vec3& p, double maxDistMm = 20);

// Texto para o laudo: "Contagem de vértebras: C2 ... L5 (n marcadas)"
QString summary(const std::vector<Label>& labels);

} // namespace vertebra
