#pragma once
#include <QWidget>
#include "Measurement.h"

class QLabel;
class QTreeWidget;

// Lista de todas as medidas da sessão, volume por elipsoide e cópia do texto para o laudo.
class MeasurementPanel : public QWidget {
    Q_OBJECT
public:
    explicit MeasurementPanel(QWidget* parent = nullptr);
    void refresh();
    QString volumeText() const;   // texto do volume calculado (vazio se não houver 3 diâmetros)
    QString reportText() const;   // todas as medidas (ou as selecionadas), uma por linha
    void selectAll();

signals:
    void measurementActivated(const QString& imageKey);

private:
    void updateVolume();
    std::vector<double> chosenDiameters(QString* source) const;

    QTreeWidget* m_tree;
    QLabel* m_volume;
    QVector<Measurement> m_items;
};
