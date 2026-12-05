#pragma once
#include <QDialog>
#include <functional>
#include <vector>
#include "core/Calculators.h"

class QLabel;
class QPushButton;
class QPlainTextEdit;
class QTabWidget;
class QDoubleSpinBox;
class QCheckBox;

// Calculadoras radiológicas (Ferramentas › Calculadoras): uma aba por sistema, resultado ao vivo e a frase pronta
// para copiar para o laudo. "Usar última medida" preenche o tamanho com a medida mais recente.
class CalculatorDialog : public QDialog {
    Q_OBJECT
public:
    explicit CalculatorDialog(QWidget* parent = nullptr);

    // Diâmetros da medida mais recente (mm): 1 = distância; 2 = bidimensional
    void setLastMeasurement(const std::vector<double>& diametersMm);
    void showCalculator(const QString& name);   // "Fleischner", "Lung-RADS", "TI-RADS"...
    calc::Result currentResult() const;
    // Washout adrenal com as densidades (UH) das ROIs; unenhanced NaN = sem fase sem contraste
    void setWashoutValues(double unenhanced, double portal, double delayed);
    QTabWidget* tabs() const { return m_tabs; }

signals:
    void insertIntoReport(const QString& text);   // "Inserir no laudo"

private:
    struct Page {
        std::function<calc::Result()> compute;
        QDoubleSpinBox* size = nullptr;        // recebe a medida
        bool sizeIsMean = true;                // média dos eixos (pulmão) ou maior eixo
        double sizeScale = 1.0;                // mm → unidade da caixa (O-RADS em cm)
        QString reference;
    };
    QWidget* buildFleischner();
    QWidget* buildLungRads();
    QWidget* buildTirads();
    QWidget* buildBosniak();
    QWidget* buildBirads();
    QWidget* buildLirads();
    QWidget* buildPirads();
    QWidget* buildOrads();
    QWidget* buildWashout();
    void addPage(QWidget* w, const QString& title);
    void update();
    void useMeasurement();

    QTabWidget* m_tabs = nullptr;
    QVector<Page> m_pages;
    QLabel* m_category = nullptr;
    QLabel* m_risk = nullptr;
    QLabel* m_recommendation = nullptr;
    QLabel* m_reference = nullptr;
    QPlainTextEdit* m_report = nullptr;
    std::vector<double> m_last;
    QPushButton* m_useMeasure = nullptr;
    QDoubleSpinBox* m_woPre = nullptr;
    QDoubleSpinBox* m_woPortal = nullptr;
    QDoubleSpinBox* m_woDelayed = nullptr;
    QCheckBox* m_woHasPre = nullptr;
};
