#pragma once
#include <QString>
#include <vector>
#include "DicomModel.h"

// Distribuição dos quadros de cada exame: gravada ao fechar o exame (ou o programa) e restaurada quando o mesmo exame
// é reaberto. Também guarda a última grade usada, para o próximo exame abrir nela.
namespace studylayout {

struct Cell {
    QString seriesUid;
    QString description;   // para achar a série se o UID mudar (ex.: exame reimportado)
    int index = 0;         // imagem exibida (da reconstrução, se houver)
    QString studyUid;      // exame do quadro quando é outro (ex.: o anterior ao lado); vazio = o próprio exame
    bool lost = false;     // mostrava uma série calculada que não se refaz sozinha (mapa ADC, MPR curvo...)
    // Reconstrução: seriesUid é a série de origem
    int reconPlane = -1;   // -1 = sem reconstrução; mpr::Plane (0 a 3) ou kObliquePlane (eixos em u e v)
    int reconMode = 0;
    double reconThickness = 0;
    Vec3 u, v;             // direita e baixo da imagem no plano oblíquo
    bool reverse = false;  // sentido de avanço dos cortes no oblíquo
    // Posição padrão do quadro (mamografia "costas com costas")
    bool flipH = false, flipV = false;
    int alignH = 0;
};
constexpr int kObliquePlane = 1000;

struct Layout {
    QString studyUid;
    int rows = 1, cols = 1;
    int active = 0;
    std::vector<Cell> cells;   // rows*cols, em ordem de leitura (seriesUid vazio = quadro vazio ou de outro exame)
    bool isEmpty() const;      // nenhum quadro com série deste exame
    QString owner(const Cell& c) const { return c.studyUid.isEmpty() ? studyUid : c.studyUid; }
};

// Gravação em AppDataLocation/layouts_exames.json (os 300 exames mais recentes)
void save(const Layout& layout);
bool load(const QString& studyUid, Layout* out);
void remove(const QString& studyUid);
QString storagePath();

// Última grade (linhas × colunas) usada
void saveLastGrid(int rows, int cols);
bool lastGrid(int* rows, int* cols);

// Série de cada quadro deste exame (pelo UID, ou pela descrição); nulo = não encontrada ou de outro exame.
// exactOnly: só pelo UID, para o exame ainda em leitura (a série certa pode não ter chegado)
std::vector<SeriesPtr> resolve(const Layout& layout, const StudyInfo& study, bool exactOnly = false);

} // namespace studylayout
