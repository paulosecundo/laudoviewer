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
    int index = 0;         // imagem exibida
};

struct Layout {
    QString studyUid;
    int rows = 1, cols = 1;
    int active = 0;
    std::vector<Cell> cells;   // rows*cols, em ordem de leitura (seriesUid vazio = quadro vazio ou de outro exame)
    bool isEmpty() const;      // nenhum quadro com série
};

// Gravação em AppDataLocation/layouts_exames.json (os 300 exames mais recentes)
void save(const Layout& layout);
bool load(const QString& studyUid, Layout* out);
void remove(const QString& studyUid);
QString storagePath();

// Última grade (linhas × colunas) usada
void saveLastGrid(int rows, int cols);
bool lastGrid(int* rows, int* cols);

// Série de cada quadro no exame aberto (pelo UID, ou pela descrição); nulo = não encontrada
std::vector<SeriesPtr> resolve(const Layout& layout, const StudyInfo& study);

} // namespace studylayout
