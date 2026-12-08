#pragma once
#include <QDialog>
#include <QIcon>
#include <vector>

class QListWidget;
class QListWidgetItem;

// Item que pode ir para a barra de ferramentas
struct ToolbarItem {
    QString id;     // identificador gravado nas configurações
    QString text;   // nome mostrado
    QIcon icon;
};

// Personalizar a barra: à esquerda os comandos disponíveis, à direita os da barra, na ordem. "|" = separador;
// "#nome" = começo de uma aba da barra.
class ToolbarDialog : public QDialog {
    Q_OBJECT
public:
    ToolbarDialog(std::vector<ToolbarItem> catalog, const QStringList& current, const QStringList& defaults,
                  QWidget* parent = nullptr);
    QStringList items() const;   // ids da barra, na ordem

    // Uso programático (testes)
    bool addItem(const QString& id);       // acrescenta ao fim da barra
    bool removeItem(const QString& id);
    bool moveItem(const QString& id, int delta);
    void addSeparator();
    bool addTab(const QString& name);                     // "#nome": começa uma aba nova
    bool renameTab(const QString& from, const QString& to);
    void restoreDefaults();

private:
    void fill(const QStringList& ids);
    void refreshAvailable();
    QListWidgetItem* makeItem(const QString& id) const;
    int rowOf(const QString& id) const;

    std::vector<ToolbarItem> m_catalog;
    QStringList m_defaults;
    QListWidget* m_available;
    QListWidget* m_bar;
};
