#include "OverlayLayout.h"

#include <algorithm>

namespace overlay {

namespace {

QStringList nonEmpty(const QStringList& l)
{
    QStringList out;
    for (const QString& s : l)
        if (!s.trimmed().isEmpty())
            out << s;
    return out;
}

// larguras de uma linha à esquerda e à direita que dividem o espaço sem se tocar
void split(int lw, int rw, int avail, int* outL, int* outR)
{
    if (lw + rw <= avail) {
        *outL = lw;
        *outR = rw;
        return;
    }
    const int half = avail / 2;
    if (lw <= half) {
        *outL = lw;
        *outR = avail - lw;
    } else if (rw <= half) {
        *outR = rw;
        *outL = avail - rw;
    } else {
        *outL = half;
        *outR = avail - half;
    }
}

} // namespace

QVector<PlacedLine> layout(const Corners& c, const QSize& area, const QFontMetrics& fm, int margin, int gap)
{
    QStringList tl = nonEmpty(c.topLeft), tr = nonEmpty(c.topRight), bl = nonEmpty(c.bottomLeft),
                br = nonEmpty(c.bottomRight);
    const int lh = fm.height();
    const int rows = std::max(0, (area.height() - 2 * margin) / lh);
    // linhas que cabem em altura: metade de cima, metade de baixo (a sobra de uma metade vai para a outra)
    int top = std::max(tl.size(), tr.size()), bottom = std::max(bl.size(), br.size());
    if (top + bottom > rows) {
        int capBottom = std::min(bottom, rows / 2);
        int capTop = std::min(top, rows - capBottom);
        capBottom = std::min(bottom, rows - capTop);
        top = capTop;
        bottom = capBottom;
        tl = tl.mid(0, top);
        tr = tr.mid(0, top);
        bl = bl.mid(0, bottom);
        br = br.mid(0, bottom);
    }

    QVector<PlacedLine> out;
    const int avail = area.width() - 2 * margin - gap;
    if (avail <= fm.horizontalAdvance(QStringLiteral("MMM")))
        return out;
    auto place = [&](const QString& text, int w, bool right, int y) {
        const QString shown = fm.horizontalAdvance(text) > w ? fm.elidedText(text, Qt::ElideRight, w) : text;
        if (shown.isEmpty() || shown == QStringLiteral("…"))
            return;
        const int sw = fm.horizontalAdvance(shown);
        const int x = right ? area.width() - margin - sw : margin;
        out.push_back({shown, QPoint(x, y + fm.ascent()), QRect(x, y, sw, lh)});
    };
    // linha i contada a partir da borda (de cima, ou de baixo para os cantos inferiores)
    auto pairRows = [&](const QStringList& left, const QStringList& rightList, bool fromBottom) {
        const int n = std::max(left.size(), rightList.size());
        for (int i = 0; i < n; ++i) {
            const int li = fromBottom ? int(left.size()) - 1 - i : i;
            const int ri = fromBottom ? int(rightList.size()) - 1 - i : i;
            const QString l = li >= 0 && li < left.size() ? left[li] : QString();
            const QString r = ri >= 0 && ri < rightList.size() ? rightList[ri] : QString();
            int wl = 0, wr = 0;
            split(l.isEmpty() ? 0 : fm.horizontalAdvance(l), r.isEmpty() ? 0 : fm.horizontalAdvance(r),
                  l.isEmpty() || r.isEmpty() ? avail + gap : avail, &wl, &wr);
            if (i == 0) {   // primeira linha junto à borda: o centro fica para a letra de orientação (A, H, P...)
                const int side = area.width() / 2 - margin - fm.horizontalAdvance(QStringLiteral("MM")) / 2 - 4;
                if (!l.isEmpty())
                    wl = std::min(wl, side);
                if (!r.isEmpty())
                    wr = std::min(wr, side);
            }
            const int y = fromBottom ? area.height() - margin - lh * (i + 1) : margin + lh * i;
            if (!l.isEmpty())
                place(l, wl, false, y);
            if (!r.isEmpty())
                place(r, wr, true, y);
        }
    };
    pairRows(tl, tr, false);
    pairRows(bl, br, true);
    return out;
}

} // namespace overlay
