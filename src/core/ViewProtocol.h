#pragma once
#include <QString>
#include <QStringList>
#include <vector>
#include "DicomModel.h"

// Protocolos de visualização configuráveis: para cada tipo de exame (modalidade + termos na descrição do estudo ou
// na região), o layout e a série de cada quadro (termos na descrição da série e plano). Aplicados ao abrir o exame.
struct ProtocolSlot {
    QString seriesTerms;   // termos separados por ";" (basta um aparecer na descrição da série); vazio = qualquer.
                           // Sem nenhum termo exato, vale a série de descrição parecida (mesmas palavras-chave)
    QString plane;         // "", "axial", "coronal" ou "sagital": exige a orientação da série
    // Reconstrução feita a partir da série escolhida (-1 = a própria série): plano (mpr::Plane), modo e espessura
    int reconPlane = -1;
    int reconMode = 0;     // mpr::Mode: 0 média, 1 MIP, 2 MinIP
    double reconThickness = 0;
    // Mesma série de outro quadro (índice), ex.: a mesma TC com janela de pulmão e de mediastino; -1 = não
    int repeatOf = -1;
    // Janela própria do quadro (ex.: pulmão num quadro e mediastino no outro)
    bool hasWindow = false;
    double windowCenter = 0, windowWidth = 0;
};

struct ViewProtocol {
    QString name;
    QString modality;      // "CT", "MR"... vazio = qualquer
    QString studyTerms;    // termos (";") na descrição do estudo, na região (BodyPart) ou nas descrições das séries
    int rows = 1, cols = 1;
    std::vector<ProtocolSlot> cells;   // rows*cols, em ordem de leitura
    bool fillRest = true;  // quadros sem série encontrada recebem as outras séries do exame, na ordem
    bool autoApply = true; // escolhido sozinho ao abrir exames parecidos (false: só pelo menu)
};

namespace protocol {

// Texto sem acentos e em minúsculas (para comparar termos)
QString normalize(const QString& s);
bool containsAny(const QString& text, const QString& terms);   // terms com ";"; vazio = true

// Plano da série pela orientação: "axial", "coronal", "sagital" ou "" (sem orientação / oblíqua demais)
QString planeOf(const SeriesInfo& s);

// Pontuação do protocolo para o estudo (-1 = não serve). Modalidade e termos do estudo valem pontos.
int score(const ViewProtocol& p, const StudyInfo& study);
// Melhor protocolo para o estudo (índice em list, -1 se nenhum); no empate, o último da lista (o mais recente)
int bestFor(const std::vector<ViewProtocol>& list, const StudyInfo& study);

// Série de cada quadro (rows*cols itens; nulo = quadro vazio). Cada série é usada uma vez, exceto nos quadros com
// reconstrução (axial, coronal e sagital da mesma série). Os pares mais parecidos são escolhidos primeiro.
std::vector<SeriesPtr> assign(const ViewProtocol& p, const StudyInfo& study);

// Palavras-chave de uma descrição (sem acentos, minúsculas), sem plano, números, espessura e palavras genéricas.
// Ex.: "AX T2 FSE 4mm" → {"t2", "fse"}
QStringList keywords(const QString& description);
// Semelhança (0 a 1) entre a descrição da série e os termos (o melhor dos termos separados por ";"): palavras que
// definem a sequência ou a fase (t1, t2, flair, dwi, pós, arterial, pulmão...) pesam mais
double similarity(const QString& description, const QString& terms);
// Termos do tipo de exame a partir da descrição do estudo (ex.: "RM DO CRÂNIO S/ CONTRASTE" → "cranio")
QString studyKeywords(const QString& studyDescription);

// O que está num quadro da tela
struct ScreenCell {
    SeriesPtr series;          // série original mostrada (a de origem, se o quadro mostra uma reconstrução)
    int reconPlane = -1;       // reconstrução mostrada (mpr::Plane), -1 = a própria série
    int reconMode = 0;
    double reconThickness = 0;
    bool hasWindow = false;
    double windowCenter = 0, windowWidth = 0;
};
// Protocolo a partir do que está na tela: termos = descrição de cada série, plano = orientação dela; o tipo de exame
// pelas palavras-chave da descrição do estudo
ViewProtocol fromScreen(const QString& name, const StudyInfo& study, int rows, int cols,
                        const std::vector<ScreenCell>& cells);
ViewProtocol fromScreen(const QString& name, const StudyInfo& study, int rows, int cols,
                        const std::vector<SeriesPtr>& seriesPerViewport);
// Descrição curta de um quadro do protocolo (ex.: "T2 FLAIR (axial) → coronal MIP 10 mm, janela 40/400")
QString describeSlot(const ProtocolSlot& slot);
// Só a reconstrução e a janela (ex.: "reconstrução coronal MIP 10 mm; janela 40/400"), vazio se não houver
QString describeExtras(const ProtocolSlot& slot);

// Exemplos iniciais (editáveis): RM de crânio, TC de abdome, TC de tórax
std::vector<ViewProtocol> examples();

// Gravação (JSON)
QString toJson(const std::vector<ViewProtocol>& list);
std::vector<ViewProtocol> fromJson(const QString& json);

} // namespace protocol
