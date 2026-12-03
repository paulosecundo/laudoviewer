#pragma once
#include <QDialog>
#include <QStringList>
#include "core/Perfusion.h"

class QTableWidget;
class QLabel;

// Gráfico da curva de realce (sinal × tempo) com a classificação e a tabela das fases.
class CurveChart : public QWidget {
    Q_OBJECT
public:
    explicit CurveChart(QWidget* parent = nullptr);
    void setCurve(const std::vector<perfusion::CurvePoint>& curve, const perfusion::Analysis& analysis);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    std::vector<perfusion::CurvePoint> m_curve;
    perfusion::Analysis m_analysis;
};

class EnhancementCurveDialog : public QDialog {
    Q_OBJECT
public:
    EnhancementCurveDialog(const QString& title, const QStringList& phaseNames,
                           const std::vector<perfusion::CurvePoint>& curve, const QString& units, QWidget* parent = nullptr);
    const perfusion::Analysis& analysis() const { return m_analysis; }
    QString reportText() const { return m_analysis.summary(); }
    QTableWidget* table() const { return m_table; }

private:
    perfusion::Analysis m_analysis;
    QTableWidget* m_table;
};
