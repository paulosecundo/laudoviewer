#pragma once
#include <QDialog>
#include <functional>
#include "core/ViewProtocol.h"

class QCheckBox;
class QComboBox;
class QLineEdit;
class QListWidget;
class QSpinBox;
class QTableWidget;

// Editor dos protocolos de visualização: lista à esquerda; à direita nome, modalidade, termos do exame, layout e,
// para cada quadro, os termos da série e o plano.
class ProtocolDialog : public QDialog {
    Q_OBJECT
public:
    // fromScreen: monta um protocolo a partir do layout e das séries da tela (botão "Criar a partir da tela")
    ProtocolDialog(std::vector<ViewProtocol> list, std::function<ViewProtocol()> fromScreen, QWidget* parent = nullptr);
    std::vector<ViewProtocol> protocols();   // com a edição em andamento gravada

    // Uso programático (testes)
    int current() const;
    void select(int index);
    void addProtocol(const ViewProtocol& p);
    void removeCurrent();
    void setLayout(int rows, int cols);
    void setSlot(int index, const QString& terms, const QString& plane);
    void setHeader(const QString& name, const QString& modality, const QString& studyTerms);
    QTableWidget* table() const { return m_table; }

private:
    void load(int index);
    void store();          // grava os campos no item atual
    void rebuildTable();
    void refreshList();

    std::vector<ViewProtocol> m_list;
    std::function<ViewProtocol()> m_fromScreen;
    int m_current = -1;
    bool m_loading = false;
    QListWidget* m_names;
    QLineEdit* m_name;
    QComboBox* m_modality;
    QLineEdit* m_studyTerms;
    QSpinBox* m_rows;
    QSpinBox* m_cols;
    QCheckBox* m_fillRest;
    QCheckBox* m_autoApply;
    QTableWidget* m_table;
};
