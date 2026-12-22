#pragma once
#include <QString>
#include <memory>
#include <vector>
#include "DicomModel.h"
#include "ImageLoader.h"

// Subtração manual: uma série com contraste menos o pré-contraste, escolhidos pelo usuário, com correção do movimento
// no plano (deslocamento e giro do pré-contraste) corte a corte.
//  - Os cortes são pareados pela posição no paciente; matrizes ou campos de visão diferentes são reamostrados.
//  - A série resultante ("subm...:<uid do pré>") é atualizada no lugar: as imagens mantêm a chave, e medidas feitas
//    nela continuam valendo.
namespace subtraction {

// Movimento aplicado ao pré-contraste, no plano da imagem: mm para a direita e para baixo da imagem (não da tela) e
// graus, no sentido da coluna para baixo, em torno do centro da imagem
struct Shift {
    double dx = 0, dy = 0, angle = 0;
    bool isNull() const { return dx == 0 && dy == 0 && angle == 0; }
    Shift operator+(const Shift& o) const { return {dx + o.dx, dy + o.dy, angle + o.angle}; }
    Shift operator-(const Shift& o) const { return {dx - o.dx, dy - o.dy, angle - o.angle}; }
};

// Pós menos pré (com o movimento) na grade do pós. Fora do pré-contraste, 0. nullptr se não forem comparáveis.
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
    double windowTop() const { return m_top; }   // fim da janela padrão (o começo é 0)
    int skippedSlices() const { return m_skipped; }   // cortes do pós sem corte correspondente no pré

private:
    void render(int i);   // refaz a imagem do corte (pode rodar em paralelo com outros cortes)
    void updateDescription();
    SeriesPtr m_pre, m_post, m_series;
    std::vector<ImageRef> m_preRefs, m_postRefs;
    std::vector<Shift> m_shifts;
    std::vector<char> m_dirty;
    std::vector<double> m_residual, m_original;
    double m_top = 1;
    int m_skipped = 0;
};

// Séries do exame que podem ser usadas: imagens originais, com posição e orientação, sem cor e com 2 cortes ou mais
std::vector<SeriesPtr> candidates(const StudyInfo& study);

} // namespace subtraction
