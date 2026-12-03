#pragma once
#include <QDialog>

class QTreeWidget;
class QTreeWidgetItem;
class QLineEdit;
class DcmItem;

// Exibe todas as tags DICOM de um arquivo, com filtro de busca.
class TagDialog : public QDialog {
    Q_OBJECT
public:
    explicit TagDialog(const QString& filePath, QWidget* parent = nullptr);

private:
    void addItems(DcmItem* item, QTreeWidgetItem* parent, const QString& charset);
    void applyFilter(const QString& text);
    QTreeWidget* m_tree;
    QLineEdit* m_filter;
};
