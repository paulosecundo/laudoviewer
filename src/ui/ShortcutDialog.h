#pragma once
#include <QDialog>
#include <QKeySequence>
#include <map>
#include <vector>

class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QTableWidget;

// Comando que pode receber atalho de teclado
struct ShortcutEntry {
    QString id;            // chave estável gravada nas configurações
    QString group;         // menu de origem (Ferramentas, Visualizar...)
    QString label;         // nome exibido
    QKeySequence defaultKey;
    QKeySequence key;      // atual
};

// Tabela de atalhos editável: clique na célula e pressione a nova tecla. Recusa salvar com atalhos repetidos.
class ShortcutDialog : public QDialog {
    Q_OBJECT
public:
    ShortcutDialog(const std::vector<ShortcutEntry>& entries, QWidget* parent = nullptr);

    // Só os atalhos diferentes do padrão (id → PortableText; vazio = sem atalho)
    std::map<QString, QString> overrides() const;
    // Atalho de um comando (para testes e para a tabela)
    bool setKey(const QString& id, const QKeySequence& key);
    QKeySequence key(const QString& id) const;
    void restoreDefaults();
    // Comandos com o mesmo atalho ("G: Rolar imagens, Seta"), vazio se não houver
    QStringList conflicts() const;
    QTableWidget* table() const { return m_table; }

public slots:
    void accept() override;

private:
    void refreshConflicts();
    void filter(const QString& text);
    std::vector<ShortcutEntry> m_entries;
    std::vector<QKeySequenceEdit*> m_editors;
    QTableWidget* m_table;
    QLabel* m_conflictLabel;
    QLineEdit* m_search;
};
