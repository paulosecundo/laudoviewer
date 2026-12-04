#pragma once
#include <QImage>
#include <QListWidget>
#include <QObject>
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;

// Imagem-chave: cópia da imagem como está na tela (janela, zoom, medidas e anotações), com a referência ao arquivo
// para voltar a ela. Acumulam-se na sessão, na coluna das medidas.
struct KeyImage {
    quint64 seq = 0;
    QString imageKey;   // arquivo#quadro (vazio em reconstruções sem arquivo)
    QString context;    // ex.: "S2 Im 12 (Abdome portal)"
    QString studyInfo;  // paciente/data, para a legenda
    QImage image;
};

class KeyImageStore : public QObject {
    Q_OBJECT
public:
    static KeyImageStore& instance();
    quint64 add(KeyImage k);
    void remove(quint64 seq);
    void clear();
    const QVector<KeyImage>& all() const { return m_items; }
    const KeyImage* find(quint64 seq) const;
    // Várias imagens numa só (grade, com a legenda de cada uma), para colar no laudo
    static QImage compose(const QVector<KeyImage>& items, int columns = 0);
signals:
    void changed();

private:
    QVector<KeyImage> m_items;
    quint64 m_seq = 0;
};

// Lista com miniaturas que pode ser arrastada para fora do programa (a imagem vai junto)
class KeyImageList : public QListWidget {
    Q_OBJECT
public:
    using QListWidget::QListWidget;

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*>& items) const override;
};

class KeyImagePanel : public QWidget {
    Q_OBJECT
public:
    explicit KeyImagePanel(QWidget* parent = nullptr);
    void refresh();
    QVector<KeyImage> selected() const;   // selecionadas, ou todas se nenhuma
    void copySelected();                  // área de transferência: uma imagem (ou a grade das selecionadas)
    KeyImageList* list() const { return m_list; }

signals:
    void imageActivated(const QString& imageKey);

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    KeyImageList* m_list;
    QLabel* m_count;
};
