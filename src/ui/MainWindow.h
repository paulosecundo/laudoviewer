#pragma once
#include <QMainWindow>
#include <QVector>
#include <atomic>
#include "Measurement.h"
#include "core/DicomModel.h"

class QGridLayout;
class QLabel;
class QActionGroup;
class SeriesBrowser;
class Viewport;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    void loadPaths(const QStringList& paths);
    void setLayoutGrid(int rows, int cols);
    void setTool(Tool t);
    Viewport* activeViewport() const { return m_active; }
    QVector<Viewport*> visibleViewports() const;
    const std::vector<StudyPtr>& studies() const { return m_studies; }
    bool findSeries(const QString& uid, StudyPtr& study, SeriesPtr& series) const;

signals:
    void loadFinished();

protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;

private:
    void buildUi();
    void buildActions();
    void setActive(Viewport* v);
    void onIndexed(const std::vector<StudyPtr>& studies);
    void onImageChanged(Viewport* v);
    void toggleMaximize(Viewport* v);
    void openFolder();
    void openFiles();
    void exportImage();
    void copyImage();
    void showTags();
    void showShortcuts();
    void applyPreset(int i);

    std::vector<StudyPtr> m_studies;
    SeriesBrowser* m_browser = nullptr;
    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QVector<Viewport*> m_viewports;
    Viewport* m_active = nullptr;
    int m_rows = 1, m_cols = 1;
    int m_savedRows = 1, m_savedCols = 1;
    bool m_maximized = false;
    Tool m_tool = Tool::WindowLevel;
    bool m_sync = true;
    bool m_syncing = false;
    bool m_loading = false;
    QLabel* m_cursorLabel = nullptr;
    QActionGroup* m_toolGroup = nullptr;
};
