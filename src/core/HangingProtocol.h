#pragma once
#include <QString>
#include <optional>
#include <vector>
#include "DicomModel.h"

// Conteúdo de um viewport dentro de uma "página" de hanging protocol.
struct ViewSlot {
    StudyPtr study;
    SeriesPtr series;          // nulo = viewport vazio
    bool flipH = false;
    bool flipV = false;
    int alignH = 0;            // -1 encosta à esquerda, 0 centro, +1 encosta à direita
    QString caption;           // ex.: "ATUAL 03/12/2026", "ANTERIOR 10/11/2025"
};

struct HangingPage {
    QString name;
    int rows = 1, cols = 1;
    std::vector<ViewSlot> views; // rows*cols itens, em ordem de leitura
};

namespace hanging {

enum class MammoView { Unknown, CC, MLO, Lateral };
MammoView classifyView(const QString& viewPosition);

bool isMammoStudy(const StudyPtr& study);

// Imagem escolhida para uma incidência (a mais recente, se houver repetição).
struct MammoImage {
    SeriesPtr series;
    ImageRef ref;
};
struct MammoSet {
    std::optional<MammoImage> rcc, lcc, rmlo, lmlo;
    bool empty() const { return !rcc && !lcc && !rmlo && !lmlo; }
};
MammoSet collectMammo(const StudyPtr& study);

// Parede torácica à direita da imagem original? Usa PatientOrientation e, se ausente, a distribuição de tecido.
bool chestWallOnRight(const ImageRef& ref);

// Slot de mamografia "costas com costas": mama direita à esquerda da tela, paredes torácicas no centro.
ViewSlot mammoSlot(const StudyPtr& study, const std::optional<MammoImage>& img, const QString& caption = {});

// Páginas: 4 incidências; com exame anterior, também CC e MLO atual × anterior.
std::vector<HangingPage> mammoPages(const StudyPtr& current, const StudyPtr& prior);

bool samePatient(const StudyPtr& a, const StudyPtr& b);

// Exame anterior mais recente do mesmo paciente (mesmo ID, ou mesmo nome se não houver ID).
StudyPtr findPrior(const StudyPtr& current, const std::vector<StudyPtr>& all, const QString& modality = {});

// Série do outro estudo mais parecida (modalidade, plano, descrição, região, nº de imagens).
SeriesPtr bestMatch(const SeriesPtr& series, const StudyPtr& other);

// Página 1×2: série atual × correspondente no exame anterior.
HangingPage comparePage(const StudyPtr& current, const SeriesPtr& series, const StudyPtr& prior);

QString studyCaption(const StudyPtr& study, bool prior);
// Posição do exame entre os abertos do mesmo paciente: "ATUAL" para a data mais recente (ou a do dia),
// "ANTERIOR 1", "ANTERIOR 2"... para as datas mais antigas. Exames do mesmo dia têm o mesmo rótulo;
// sem data, o exame fica depois de todos os datados. Vazio se o estudo for nulo.
QString studyRank(const StudyPtr& study, const std::vector<StudyPtr>& all);
// Legenda com a posição no topo do quadro: "ATUAL · 03/12/2026", "ANTERIOR 1 · 10/11/2025 (há 1 ano)".
// Uma legenda do protocolo que começa por ATUAL/ANTERIOR recebe o rótulo numerado no lugar da palavra.
QString rankedCaption(const QString& rank, const StudyPtr& study, const QString& caption);
// Intervalo entre as datas (AAAAMMDD) em texto: "há 12 dias", "há 3 meses", "há 1 ano e 2 meses"; vazio se inválidas
QString intervalText(const QString& fromDate, const QString& toDate);

} // namespace hanging
