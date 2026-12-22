#pragma once
#include <QDialog>
#include <QPointer>
#include <functional>
#include "core/GuidedMeasure.h"

class QComboBox;
class QLabel;
class QListWidget;
class QMouseEvent;
class QPainter;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class Viewport;

// Janela de ferramenta das medidas guiadas (TA-GT, NASCET/ECST, cálculo renal, derrame pleural, costelas, colapso vertebral).
// Enquanto aberta, o botão esquerdo nos quadros marca o passo pedido; o direito, o do meio e a roda continuam com as
// funções normais (janela, zoom, rolagem), e Shift + botão esquerdo usa a ferramenta normal.
class GuidedMeasureDialog : public QDialog {
    Q_OBJECT
public:
    using InsertText = std::function<void(const QString&)>;
    GuidedMeasureDialog(guided::Kind kind, InsertText insert, QWidget* parent = nullptr);
    ~GuidedMeasureDialog() override;

    guided::Kind kind() const { return m_kind; }
    void setKind(guided::Kind k);
    const QVector<guided::Mark>& marks() const { return m_marks; }
    guided::Result result() const;
    QString resultText() const { return result().text; }
    void setSide(guided::Side s);
    void setRibStart(int n);
    void setLevel(const QString& level);   // colapso vertebral; vazio = automático (contador de vértebras)
    void undo();
    void skip();
    void restart();
    // Marca programaticamente (testes): pontos da tela do quadro
    bool addPoint(Viewport& v, const QPointF& screen);
    bool addLine(Viewport& v, const QPointF& a, const QPointF& b);

protected:
    void showEvent(QShowEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    bool onMouse(Viewport& v, QMouseEvent* e);
    void paintOverlay(QPainter& p, const Viewport& v);
    void installHooks();
    void removeHooks();
    bool makePoint(Viewport& v, const QPointF& screen, guided::Point* out) const;
    void commit(guided::Mark m, Viewport& v);
    void refresh();
    void repaintViewports();
    guided::Options options() const;

    guided::Kind m_kind;
    InsertText m_insert;
    QVector<guided::Mark> m_marks;
    bool m_hooked = false;
    // linha em desenho
    QPointer<Viewport> m_draftView;
    bool m_drafting = false;
    guided::Point m_draftA, m_draftB;
    QPointF m_draftScreenA;
    double m_stoneCenterX = 0;

    QLabel* m_title = nullptr;
    QLabel* m_prompt = nullptr;
    QListWidget* m_steps = nullptr;
    QComboBox* m_side = nullptr;
    QSpinBox* m_ribStart = nullptr;
    QComboBox* m_ribDir = nullptr;
    QLabel* m_ribRow = nullptr;
    QLabel* m_sideRow = nullptr;
    QComboBox* m_level = nullptr;
    QLabel* m_levelRow = nullptr;
    QString m_studyUid;               // exame da 1ª marca (rótulos do contador de vértebras)
    QPlainTextEdit* m_text = nullptr;
    QLabel* m_details = nullptr;
    QPushButton* m_skip = nullptr;
};
