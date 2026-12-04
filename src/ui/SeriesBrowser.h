#pragma once
#include <QHash>
#include <QTreeWidget>
#include "core/DicomModel.h"

// Lista de estudos e séries com miniaturas (arrastável para os viewports).
class SeriesBrowser : public QTreeWidget {
    Q_OBJECT
public:
    explicit SeriesBrowser(QWidget* parent = nullptr);
    void setStudies(const std::vector<StudyPtr>& studies);
    QIcon thumbnail(const QString& seriesUid) const { return m_icons.value(seriesUid); }

signals:
    void seriesActivated(const QString& seriesUid);

protected:
    void resizeEvent(QResizeEvent* e) override;
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override;
    QStringList mimeTypes() const override;

private slots:
    void onThumbnail(const QString& uid, const QImage& img);

private:
    void generateThumbnails(const std::vector<SeriesPtr>& series);
    QHash<QString, QTreeWidgetItem*> m_items;
    QHash<QString, QIcon> m_icons;
};
