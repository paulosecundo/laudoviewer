#pragma once
#include <QDialog>
#include <QVector>
#include <functional>
#include "Measurement.h"
#include "core/ImageCache.h"

class QTableWidget;
class QLabel;
class QPushButton;
class HistogramWidget;

// Estatísticas das ROIs (Ferramentas › Estatísticas das ROIs): tabela com área, média, DP, mediana, mínimo, máximo e
// número de pixels de cada ROI (elipse, retângulo, polígono), histograma da selecionada, cópia para o laudo / CSV,
// cópia da ROI para as outras séries no mesmo lugar e washout adrenal com três ROIs.
class RoiDialog : public QDialog {
    Q_OBJECT
public:
    struct Row {
        Measurement m;
        measure::RoiStats stats;
        QString units;
        QVector<double> values;
    };
    using ImageLookup = std::function<ImagePtr(const QString& imageKey)>;
    using Propagate = std::function<int(const Measurement&)>;
    RoiDialog(ImageLookup images, Propagate propagate, QWidget* parent = nullptr);

    void refresh();
    const QVector<Row>& rows() const { return m_rows; }
    QTableWidget* table() const { return m_table; }
    QString tableText(bool csv) const;      // texto da tabela (TSV para colar, ou CSV com ";" e vírgula decimal)
    QString reportText() const;             // frases para o laudo (selecionadas, ou todas)
    bool exportCsv(const QString& path) const;
    int propagateSelected();                // copia as ROIs selecionadas para as outras séries; devolve quantas
    // Washout com as 3 ROIs selecionadas, em ordem de série (sem contraste, portal, tardia) ou 2 (portal, tardia)
    bool washoutFromSelection(double* unenhanced, double* portal, double* delayed) const;

signals:
    void insertIntoReport(const QString& text);
    void washoutRequested(double unenhanced, double portal, double delayed);

private:
    QVector<int> selectedRows() const;
    void updateHistogram();

    ImageLookup m_images;
    Propagate m_propagate;
    QVector<Row> m_rows;
    QTableWidget* m_table = nullptr;
    HistogramWidget* m_hist = nullptr;
    QLabel* m_info = nullptr;
    QPushButton* m_washout = nullptr;
};
