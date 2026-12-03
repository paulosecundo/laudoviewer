#pragma once
#include <QDialog>
#include <vector>
#include "core/DicomNetwork.h"
#include "core/StudyDatabase.h"

class QComboBox;
class QDateEdit;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QTabWidget;
class QTableWidget;

// Janela "Banco de exames": exames deste computador e consulta ao PACS.
class StudyBrowser : public QDialog {
    Q_OBJECT
public:
    StudyBrowser(StudyDatabase* db, StoreServer* server, QWidget* parent = nullptr);

    void refreshLocal();
    void queryRemote();
    void setNameFilter(const QString& text);
    void setPeriod(int index);              // índice do combo "Período" (0 = qualquer)
    void selectTab(int index);              // 0 = este computador, 1 = PACS
    // Importação em segundo plano (pasta, CD ou arquivos)
    void importPaths(const QStringList& paths, bool copy);
    void retrieveSelected(bool openAfter);
    QTableWidget* localTable() const { return m_local; }
    QTableWidget* remoteTable() const { return m_remote; }
    QString selectedLocalStudy() const;
    QStringList selectedLocalStudies() const;
    // Envia os exames selecionados para a estação nodeIndex (índice em appSettings().nodes)
    void sendSelected(int nodeIndex);
    // Grava os exames selecionados em outDir (CD/pendrive), com ou sem o visualizador
    void exportMediaSelected(const QString& outDir, bool includeViewer);
    bool busy() const { return m_busy; }

signals:
    void openStudyRequested(const QStringList& files);
    void importFinished(int imported, int skipped);
    void queryFinished(int count, const QString& error);
    void retrieveFinished(const QString& studyUid, bool ok, const QString& error);
    void sendFinished(int sent, const QString& error);
    void mediaExportFinished(int files, const QString& dicomDir, const QString& error);
    void serverStateChanged();

public slots:
    void updateServerStatus();

private:
    StudyQuery currentQuery() const;
    void fillTable(QTableWidget* t, const std::vector<StudyRow>& rows, bool remote);
    void openSelected();
    void importFolder();
    void importCd();
    void exportAnonymized();
    void askSend();
    void askExportMedia();
    void deleteSelected();
    void showFiles();
    void testNode();
    void toggleServer();
    void reloadNodes();
    void setBusy(bool on, const QString& message = {});
    DicomNode currentNode(bool* ok) const;

    StudyDatabase* m_db;
    StoreServer* m_server;
    QLineEdit* m_name;
    QLineEdit* m_id;
    QComboBox* m_period;
    QDateEdit* m_from;
    QDateEdit* m_to;
    QComboBox* m_modality;
    QLineEdit* m_text;
    QTabWidget* m_tabs;
    QTableWidget* m_local;
    QTableWidget* m_remote;
    QComboBox* m_node;
    QLabel* m_serverLabel;
    QPushButton* m_serverButton;
    QProgressBar* m_progress;
    QLabel* m_status;
    std::vector<StudyRow> m_remoteRows;
    bool m_busy = false;
};
