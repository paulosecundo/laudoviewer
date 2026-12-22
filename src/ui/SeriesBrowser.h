#pragma once
#include <QHash>
#include <QSet>
#include <QTreeWidget>
#include "core/DicomModel.h"

class QLabel;
class QLineEdit;

// Lista de estudos e séries com miniaturas (arrastável para os viewports).
class SeriesBrowser : public QTreeWidget {
    Q_OBJECT
public:
    explicit SeriesBrowser(QWidget* parent = nullptr);
    void setStudies(const std::vector<StudyPtr>& studies);
    // Séries que estão nos quadros (contorno) e a do quadro ativo (contorno laranja)
    void setShownSeries(const QSet<QString>& shown, const QString& active);
    int wheelStep() const;   // pixels por "clique" da roda: cerca de meia série
    QIcon thumbnail(const QString& seriesUid) const { return m_icons.value(seriesUid); }
    // Filtro da barra de pesquisa: só as séries que casam (e os exames delas) ficam na lista
    void setFilter(const QString& text);
    QString filter() const { return m_filter; }
    int matchCount() const { return m_matches; }
    int seriesCount() const { return int(m_items.size()); }
    void moveCurrent(int step);   // próxima/anterior entre as séries visíveis
    void activateCurrent();       // abre no quadro ativo a selecionada (ou a primeira visível)

signals:
    void seriesActivated(const QString& seriesUid);
    void filterApplied();

protected:
    void resizeEvent(QResizeEvent* e) override;
    void wheelEvent(QWheelEvent* e) override;
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override;
    QStringList mimeTypes() const override;

private slots:
    void onThumbnail(const QString& uid, const QImage& img);

private:
    void generateThumbnails(const std::vector<SeriesPtr>& series);
    QHash<QString, QTreeWidgetItem*> m_items;
    QHash<QString, QIcon> m_icons;
    int markOf(const QString& uid) const { return uid == m_activeUid ? 2 : m_shown.contains(uid) ? 1 : 0; }
    void applyFilter();
    std::vector<QTreeWidgetItem*> visibleSeries() const;
    std::vector<StudyPtr> m_studies;
    QString m_filter;
    int m_matches = 0;
    QSet<QString> m_collapsed;   // exames recolhidos antes da pesquisa (que abre todos)
    QSet<QString> collapsedNow() const;
    QSet<QString> m_shown;
    QString m_activeUid;
    class QPropertyAnimation* m_scroll = nullptr;   // rolagem suave da roda
    double m_wheelRest = 0;                          // fração de pixel que sobrou (rodas de alta resolução)
};

// Painel "Estudos e séries": barra de pesquisa em cima da lista
class SeriesPanel : public QWidget {
    Q_OBJECT
public:
    explicit SeriesPanel(SeriesBrowser* browser, QWidget* parent = nullptr);
    QLineEdit* searchField() const { return m_search; }
    void focusSearch();

signals:
    void searchFinished();   // Enter ou Esc: o teclado volta ao quadro

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void updateStatus();
    SeriesBrowser* m_browser;
    QLineEdit* m_search;
    QLabel* m_status;
};
