#pragma once
#include <QWidget>
#include <functional>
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
    // Nomes sugeridos para uma medida (lesões do exame anterior perto dela e o próximo "Lesão N")
    void setSuggestionProvider(std::function<QStringList(const Measurement&)> f) { m_suggestions = std::move(f); }
    // Pergunta o nome (os testes trocam a caixa de diálogo): sugestões, nome atual → nome (vazio = cancelado)
    static std::function<QString(QWidget*, const QStringList&, const QString&)> s_namePrompt;
    bool promptName(int row);   // linha da lista; true se o nome foi escolhido

signals:
    void measurementActivated(const QString& imageKey);
    void renameRequested(quint64 seq, const QString& name);

private:
    void updateVolume();
    std::vector<double> chosenDiameters(QString* source) const;

    QTreeWidget* m_tree;
    QLabel* m_volume;
    QVector<Measurement> m_items;
    std::function<QStringList(const Measurement&)> m_suggestions;
};
