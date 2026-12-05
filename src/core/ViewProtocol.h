#pragma once
#include <QString>
#include <QStringList>
#include <vector>
#include "DicomModel.h"

// Protocolos de visualização configuráveis: para cada tipo de exame (modalidade + termos na descrição do estudo ou
// na região), o layout e a série de cada quadro (termos na descrição da série e plano). Aplicados ao abrir o exame.
struct ProtocolSlot {
    QString seriesTerms;   // termos separados por ";" (basta um aparecer na descrição da série); vazio = qualquer
    QString plane;         // "", "axial", "coronal" ou "sagital": exige a orientação da série
};

struct ViewProtocol {
    QString name;
    QString modality;      // "CT", "MR"... vazio = qualquer
    QString studyTerms;    // termos (";") na descrição do estudo, na região (BodyPart) ou nas descrições das séries
    int rows = 1, cols = 1;
    std::vector<ProtocolSlot> cells;   // rows*cols, em ordem de leitura
    bool fillRest = true;
    bool autoApply = true; // escolhido sozinho ao abrir exames parecidos (false: só pelo menu)  // quadros sem série encontrada recebem as outras séries do exame, na ordem
};

namespace protocol {

// Texto sem acentos e em minúsculas (para comparar termos)
QString normalize(const QString& s);
bool containsAny(const QString& text, const QString& terms);   // terms com ";"; vazio = true

// Plano da série pela orientação: "axial", "coronal", "sagital" ou "" (sem orientação / oblíqua demais)
QString planeOf(const SeriesInfo& s);

// Pontuação do protocolo para o estudo (-1 = não serve). Modalidade e termos do estudo valem pontos.
int score(const ViewProtocol& p, const StudyInfo& study);
// Melhor protocolo para o estudo (índice em list, -1 se nenhum)
int bestFor(const std::vector<ViewProtocol>& list, const StudyInfo& study);

// Série de cada quadro (rows*cols itens; nulo = quadro vazio). Cada série é usada uma vez.
std::vector<SeriesPtr> assign(const ViewProtocol& p, const StudyInfo& study);

// Protocolo a partir do que está na tela: termos = descrição de cada série, plano = orientação dela
ViewProtocol fromScreen(const QString& name, const StudyInfo& study, int rows, int cols,
                        const std::vector<SeriesPtr>& seriesPerViewport);

// Exemplos iniciais (editáveis): RM de crânio, TC de abdome, TC de tórax
std::vector<ViewProtocol> examples();

// Gravação (JSON)
QString toJson(const std::vector<ViewProtocol>& list);
std::vector<ViewProtocol> fromJson(const QString& json);

} // namespace protocol
