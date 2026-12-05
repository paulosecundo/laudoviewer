#pragma once
#include <QFontMetrics>
#include <QPoint>
#include <QSize>
#include <QStringList>
#include <QVector>

// Distribui os textos dos quatro cantos do quadro sem sobreposição: em quadros estreitos, cada linha ganha a largura
// que sobra do canto oposto (e é abreviada com "…" se não couber); em quadros baixos, as linhas do fim de cada lista
// (as menos importantes) deixam de aparecer.
namespace overlay {

struct PlacedLine {
    QString text;
    QPoint baseline;   // posição de desenho (x, linha de base)
    QRect box;         // retângulo ocupado
};

struct Corners {
    QStringList topLeft, topRight, bottomLeft, bottomRight;   // em ordem de importância
};

QVector<PlacedLine> layout(const Corners& c, const QSize& area, const QFontMetrics& fm, int margin = 6, int gap = 12);

} // namespace overlay
