#pragma once
#include <QString>
#include <memory>
#include <vector>
#include "DicomModel.h"
#include "ImageLoader.h"

// Subtração manual: uma série com contraste menos o pré-contraste, escolhidos pelo usuário, com correção do movimento
// no plano (deslocamento e giro do pré-contraste) e entre cortes (o pré é lido em outra profundidade), corte a corte.
//  - Os cortes são pareados pela posição no paciente; matrizes ou campos de visão diferentes são reamostrados.
//  - A série resultante ("subm...:<uid do pré>") é atualizada no lugar: as imagens mantêm a chave, e medidas feitas
//    nela continuam valendo.
namespace subtraction {

// Movimento aplicado ao pré-contraste, no plano da imagem: mm para a direita e para baixo da imagem (não da tela) e
// graus, no sentido da coluna para baixo, em torno do centro da imagem. dz: mm na direção dos próximos cortes da série
struct Shift {
    double dx = 0, dy = 0, angle = 0, dz = 0;
    bool isNull() const { return dx == 0 && dy == 0 && angle == 0 && dz == 0; }
    Shift operator+(const Shift& o) const { return {dx + o.dx, dy + o.dy, angle + o.angle, dz + o.dz}; }
};

// Pós menos pré (com o movimento no plano; dz não entra aqui) na grade do pós. Fora do pré-contraste, 0. nullptr se não forem comparáveis.
// residual: média da parte negativa. O contraste só soma sinal; valores negativos vêm de desalinhamento (e de ruído).
std::shared_ptr<LoadedImage> subtract(const LoadedImage& pre, const LoadedImage& post, const Shift& s,
                                      double* residual = nullptr);

class Manual {
public:
    // Calcula todos os cortes (lê as imagens: chamar fora da interface). nullptr e a mensagem se não der.
    static std::shared_ptr<Manual> create(const SeriesPtr& pre, const SeriesPtr& post, QString* error = nullptr);
    static QString uidFor(const SeriesInfo& pre, const SeriesInfo& post);
    // Subtração já criada nesta sessão com este uid (para retomar os ajustes)
    static std::shared_ptr<Manual> find(const QString& seriesUid);
    static void registerSession(const std::shared_ptr<Manual>& m);

    const SeriesPtr& series() const { return m_series; }
    const SeriesPtr& pre() const { return m_pre; }
    const SeriesPtr& post() const { return m_post; }
    int count() const { return int(m_shifts.size()); }
    Shift shift(int i) const { return m_shifts[size_t(i)]; }
    void setShift(int i, const Shift& s);        // só anota; recompute() refaz a imagem
    bool isDirty(int i) const { return m_dirty[size_t(i)]; }
    void recompute(int i);
    std::vector<int> recomputePending();         // refaz os que faltam (em paralelo) e diz quais
    int correctedCount() const;
    double residual(int i) const { return m_residual[size_t(i)]; }            // com a correção
    double originalResidual(int i) const { return m_original[size_t(i)]; }    // sem correção
    // Posição lida no pré-contraste, em número de corte (1 = primeiro; 12,5 = entre o 12 e o 13), já com o dz.
    // -1: fora da pilha do pré (a subtração desse corte fica vazia)
    double preSlice(int i) const;
    double sliceGap() const { return m_gap; }    // espaçamento entre os cortes do pré (mm)
    double windowTop() const { return m_top; }   // fim da janela padrão (o começo é 0)
    int skippedSlices() const { return m_skipped; }   // cortes do pós sem corte correspondente no pré

private:
    void render(int i);   // refaz a imagem do corte (pode rodar em paralelo com outros cortes)
    void updateDescription();
    SeriesPtr m_pre, m_post, m_series;
    bool locate(int i, double dz, size_t* lower, double* fraction) const;
    ImagePtr preImage(int i, double dz) const;   // corte do pré na profundidade pedida (interpolado); nullptr fora
    std::vector<ImageRef> m_postRefs;
    std::vector<ImageRef> m_stack;               // cortes do pré em ordem de posição, sem repetidos
    std::vector<double> m_stackZ;
    std::vector<size_t> m_match;                 // corte do pré na posição de cada corte do pós
    double m_direction = 1;                      // sentido dos próximos cortes em relação à ordem de m_stackZ
    bool m_preReversed = false;                  // a série do pré está na ordem inversa da de m_stack
    double m_gap = 0;
    std::vector<Shift> m_shifts;
    std::vector<char> m_dirty;
    std::vector<double> m_residual, m_original;
    double m_top = 1;
    int m_skipped = 0;
};

// Séries do exame que podem ser usadas: imagens originais, com posição e orientação, sem cor e com 2 cortes ou mais
std::vector<SeriesPtr> candidates(const StudyInfo& study);

} // namespace subtraction
