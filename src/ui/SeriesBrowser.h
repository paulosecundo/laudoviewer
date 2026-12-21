#pragma once
#include <QHash>
#include <QSet>
#include <QTreeWidget>
#include "core/DicomModel.h"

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

signals:
    void seriesActivated(const QString& seriesUid);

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
    QSet<QString> m_shown;
    QString m_activeUid;
    class QPropertyAnimation* m_scroll = nullptr;   // rolagem suave da roda
    double m_wheelRest = 0;                          // fração de pixel que sobrou (rodas de alta resolução)
};
