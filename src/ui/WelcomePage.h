#pragma once
#include <QWidget>
#include "core/RecentStudies.h"

class QLabel;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

// Tela inicial, mostrada quando nenhum exame está aberto: atalhos para abrir (pasta, CD/DVD, .zip, banco, PACS),
// exames recentes, validade da licença e o aviso de uso não médico.
class WelcomePage : public QWidget {
    Q_OBJECT
public:
    explicit WelcomePage(QWidget* parent = nullptr);
    void refresh();                                 // relê os recentes, a licença e a privacidade
    QTreeWidget* recentList() const { return m_recent; }
    void setBackVisible(bool on);                   // "Voltar ao exame" quando há exame aberto

signals:
    void openFolderRequested();
    void openCdRequested();
    void openZipRequested();
    void databaseRequested();
    void pacsRequested();
    void openRecentRequested(const QStringList& paths);
    void backRequested();

private:
    void activate(QTreeWidgetItem* item);

    QLabel* m_license = nullptr;
    QTreeWidget* m_recent = nullptr;
    QLabel* m_empty = nullptr;
    QPushButton* m_back = nullptr;
    QPushButton* m_clear = nullptr;
    QVector<recent::Entry> m_entries;
};
