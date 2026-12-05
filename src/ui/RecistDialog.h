#pragma once
#include <QDialog>
#include <functional>
#include "core/Recist.h"

class QTableWidget;
class QComboBox;
class QCheckBox;
class QLabel;

// Acompanhamento de lesões (Ferramentas › Acompanhamento RECIST, Ctrl+Alt+R): lesões-alvo nas linhas, exames do
// paciente nas colunas (diâmetros em mm), soma, variação em relação ao basal e ao nadir e resposta por RECIST 1.1 ou
// mRECIST. "Usar última medida" põe a medida mais recente na lesão selecionada do exame atual. Gravado por paciente.
class RecistDialog : public QDialog {
    Q_OBJECT
public:
    explicit RecistDialog(QWidget* parent = nullptr);

    void setPatient(const QString& patientKey, const QString& patientName);
    void setCurrentStudy(const QString& studyUid, const QString& date);   // AAAAMMDD
    // Diâmetro da medida mais recente (mm): eixo curto para linfonodo; NaN se não houver
    void setLastMeasurementProvider(std::function<double(bool lymphNode)> f) { m_lastMeasure = std::move(f); }

    const recist::Tracking& tracking() const { return m_t; }
    int addLesion(const QString& location, bool lymphNode);      // devolve o id
    void setDiameter(int lesionId, const QString& studyUid, double mm);
    bool useLastMeasurement(int lesionId);                       // no exame atual
    void setNonTarget(recist::NonTarget n);                      // exame atual
    void setNewLesion(bool on);
    void setCriteria(recist::Criteria c);
    QString reportText() const;                                  // do exame atual (ou do último)
    QTableWidget* table() const { return m_table; }
    int selectedLesionId() const;

signals:
    void insertIntoReport(const QString& text);

private:
    void rebuild();
    void changed();
    int currentExamIndex() const;
    void onCellChanged(int row, int col);

    recist::Tracking m_t;
    QString m_currentUid, m_currentDate;
    std::function<double(bool)> m_lastMeasure;
    QTableWidget* m_table = nullptr;
    QComboBox* m_criteria = nullptr;
    QComboBox* m_nonTarget = nullptr;
    QCheckBox* m_newLesion = nullptr;
    QLabel* m_patient = nullptr;
    QLabel* m_result = nullptr;
    QLabel* m_warnings = nullptr;
    QStringList m_columnUids;   // uid de cada coluna de exame (a do exame atual pode ainda não estar gravada)
    bool m_building = false;
};
