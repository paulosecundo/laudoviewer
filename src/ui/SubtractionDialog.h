#pragma once
#include <QDialog>
#include <QPointer>
#include <functional>
#include "core/Subtraction.h"

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QGroupBox;
class QLabel;
class QMouseEvent;
class QPushButton;
class QTimer;
class Viewport;

// Subtração manual do dinâmico: escolha das séries e correção do movimento no plano, com a imagem atualizada na hora.
// Com "Ajustar arrastando na imagem", nos quadros que mostram a subtração o botão esquerdo desloca o pré-contraste e
// Ctrl + esquerdo o gira e Alt + esquerdo (para cima ou para baixo) o leva a outro corte; Shift + esquerdo e os outros botões seguem com as funções normais.
class SubtractionDialog : public QDialog {
    Q_OBJECT
public:
    // show(estudo, série): põe a série calculada no exame e no quadro ativo; renamed(): a descrição mudou
    using ShowSeries = std::function<void(const StudyPtr&, const SeriesPtr&)>;
    SubtractionDialog(ShowSeries show, std::function<void()> renamed, QWidget* parent = nullptr);
    ~SubtractionDialog() override;

    enum Scope { ThisSlice, FromHere, AllSlices };

    // Exame do quadro ativo e a série dele: sugere as fases ou retoma uma subtração manual já feita
    void setStudy(const StudyPtr& study, const SeriesPtr& active);
    bool selectSeries(const QString& postUid, const QString& preUid);
    void calculate();
    std::shared_ptr<subtraction::Manual> current() const { return m_sub; }
    void setScope(Scope s);
    int slice() const { return m_slice; }
    void flush();   // refaz já os cortes pendentes

signals:
    void calculated(bool ok, const QString& message);

protected:
    void showEvent(QShowEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    void installHook();
    void removeHook();
    bool onMouse(Viewport& v, QMouseEvent* e);
    Viewport* target() const;             // quadro com a subtração (o ativo, de preferência)
    void setCurrent(const std::shared_ptr<subtraction::Manual>& m);
    void onImageChanged(Viewport* v);
    void applyDelta(const subtraction::Shift& delta);
    void applyFromFields();
    void refreshFields();
    void refreshViews(const std::vector<int>& slices);
    void applyWindow();
    void resetSlices(bool all);

    ShowSeries m_show;
    std::function<void()> m_renamed;
    StudyPtr m_study;
    std::shared_ptr<subtraction::Manual> m_sub;
    int m_slice = 0;
    // Eixos da imagem na tela (giro e espelhamento do quadro): os campos falam em direita e baixo da tela
    QPointF m_ux{1, 0}, m_uy{0, 1};
    subtraction::Shift toScreen(const subtraction::Shift& s) const;
    subtraction::Shift toImage(const subtraction::Shift& s) const;
    bool m_hooked = false, m_busy = false, m_filling = false;
    QTimer* m_pending;                    // os outros cortes são refeitos quando o ajuste para
    // arrasto
    QPointer<Viewport> m_dragView;
    enum DragMode { Move, Rotate, Depth } m_dragMode = Move;
    QPointF m_dragLast;

    QComboBox *m_post, *m_pre, *m_scope;
    QPushButton* m_calc;
    QGroupBox* m_fix;
    QDoubleSpinBox *m_dx, *m_dy, *m_angle, *m_dz;
    QCheckBox *m_drag, *m_edges;
    QLabel *m_sliceLabel, *m_status;
};
