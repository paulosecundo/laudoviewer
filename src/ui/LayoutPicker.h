#pragma once
#include <QWidget>

// Seletor de layout em grade: passar o mouse destaca linhas × colunas, clicar escolhe.
class LayoutPicker : public QWidget {
    Q_OBJECT
public:
    LayoutPicker(int maxRows, int maxCols, QWidget* parent = nullptr);
    QSize sizeHint() const override;
    // Layout atual (fica marcado quando o mouse não está sobre a grade)
    void setCurrent(int rows, int cols);
    QRect cellRect(int row, int col) const;   // para testes
    int hoverRows() const { return m_hoverRows; }
    int hoverCols() const { return m_hoverCols; }

signals:
    void picked(int rows, int cols);

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;

private:
    bool cellAt(const QPoint& p, int* row, int* col) const;
    int m_maxRows, m_maxCols;
    int m_rows = 1, m_cols = 1;
    int m_hoverRows = 0, m_hoverCols = 0;
    static constexpr int kCell = 24, kGap = 3, kMargin = 6, kLabel = 22;
};
