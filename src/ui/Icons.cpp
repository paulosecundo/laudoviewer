#include "Icons.h"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QtMath>
#include <functional>
#include <map>

namespace {

// Cubo (paciente) em perspectiva oblíqua com um plano destacado: 0 axial, 1 coronal, 2 sagital
void planeIcon(QPainter& p, const QColor& fg, const QColor& accent, int which)
{
    const QPointF f0(3, 9), f1(15, 9), f2(15, 21), f3(3, 21);      // face da frente
    const QPointF o(6, -6);                                          // profundidade
    QPolygonF plane;
    if (which == 0)
        plane << QPointF(3, 15) << QPointF(15, 15) << QPointF(15, 15) + o << QPointF(3, 15) + o;
    else if (which == 1)
        plane << f0 + o * 0.5 << f1 + o * 0.5 << f2 + o * 0.5 << f3 + o * 0.5;
    else
        plane << QPointF(9, 9) << QPointF(9, 21) << QPointF(9, 21) + o << QPointF(9, 9) + o;
    QColor fill = accent;
    fill.setAlpha(200);
    p.save();
    QPen thin(fg, 1.1);
    p.setPen(thin);
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(QPolygonF({f0, f1, f2, f3}));
    p.drawPolyline(QPolygonF({f0, f0 + o, f1 + o, f1}));
    p.drawLine(f1 + o, f2 + o);
    p.drawLine(f2 + o, f2);
    p.setPen(QPen(accent, 1.4));
    p.setBrush(fill);
    p.drawPolygon(plane);
    p.restore();
}


using Draw = std::function<void(QPainter&, const QColor& fg, const QColor& accent)>;

// Seta com ponta, de a para b
void arrowLine(QPainter& p, QPointF a, QPointF b, double head = 3.2)
{
    p.drawLine(a, b);
    const double ang = std::atan2(b.y() - a.y(), b.x() - a.x());
    const QPointF l = b - QPointF(std::cos(ang - 0.5), std::sin(ang - 0.5)) * head;
    const QPointF r = b - QPointF(std::cos(ang + 0.5), std::sin(ang + 0.5)) * head;
    p.drawLine(b, l);
    p.drawLine(b, r);
}

const std::map<QString, Draw>& table()
{
    static const std::map<QString, Draw> t = {
        {QStringLiteral("open"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath f;
             f.moveTo(3, 6); f.lineTo(9, 6); f.lineTo(11, 8); f.lineTo(20, 8); f.lineTo(20, 19); f.lineTo(3, 19);
             f.closeSubpath();
             p.drawPath(f);
             p.setBrush(a);
             QPainterPath front;
             front.moveTo(3, 19); front.lineTo(6, 11); front.lineTo(22, 11); front.lineTo(20, 19); front.closeSubpath();
             p.drawPath(front);
         }},
        {QStringLiteral("database"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QRectF(5, 3, 14, 5));
             p.drawLine(QPointF(5, 5.5), QPointF(5, 18.5));
             p.drawLine(QPointF(19, 5.5), QPointF(19, 18.5));
             p.drawArc(QRectF(5, 9, 14, 5), 180 * 16, 180 * 16);
             p.drawArc(QRectF(5, 16, 14, 5), 180 * 16, 180 * 16);
             p.setPen(QPen(a, 2));
             p.drawPoint(QPointF(16, 12));
         }},
        {QStringLiteral("pacs"), [](QPainter& p, const QColor& fg, const QColor& a) {
             p.drawEllipse(QRectF(3, 3, 18, 18));
             p.drawEllipse(QRectF(8, 3, 8, 18));
             p.drawLine(QPointF(3, 12), QPointF(21, 12));
             p.setPen(QPen(a, 1.6));
             p.drawLine(QPointF(4.5, 7.5), QPointF(19.5, 7.5));
             p.drawLine(QPointF(4.5, 16.5), QPointF(19.5, 16.5));
             Q_UNUSED(fg);
         }},
        {QStringLiteral("wl"), [](QPainter& p, const QColor& fg, const QColor&) {
             p.drawEllipse(QRectF(4, 4, 16, 16));
             QPainterPath half;
             half.moveTo(12, 4);
             half.arcTo(QRectF(4, 4, 16, 16), 90, 180);
             half.closeSubpath();
             p.fillPath(half, fg);
         }},
        {QStringLiteral("pan"), [](QPainter& p, const QColor&, const QColor&) {
             arrowLine(p, {12, 12}, {12, 3});
             arrowLine(p, {12, 12}, {12, 21});
             arrowLine(p, {12, 12}, {3, 12});
             arrowLine(p, {12, 12}, {21, 12});
         }},
        {QStringLiteral("zoom"), [](QPainter& p, const QColor&, const QColor&) {
             p.drawEllipse(QRectF(3, 3, 13, 13));
             p.drawLine(QPointF(14, 14), QPointF(21, 21));
             p.drawLine(QPointF(6.5, 9.5), QPointF(12.5, 9.5));
             p.drawLine(QPointF(9.5, 6.5), QPointF(9.5, 12.5));
         }},
        {QStringLiteral("length"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(4, 20), QPointF(20, 4));
             p.drawLine(QPointF(2, 18), QPointF(6, 22));
             p.drawLine(QPointF(18, 2), QPointF(22, 6));
             p.setPen(QPen(a, 1.4));
             for (double k : {0.3, 0.5, 0.7})
                 p.drawLine(QPointF(4 + 16 * k - 1.5, 20 - 16 * k - 1.5), QPointF(4 + 16 * k + 1.5, 20 - 16 * k + 1.5));
         }},
        {QStringLiteral("angle"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(4, 19), QPointF(20, 19));
             p.drawLine(QPointF(4, 19), QPointF(16, 5));
             p.setPen(QPen(a, 1.6));
             p.drawArc(QRectF(-4, 11, 16, 16), 0, 50 * 16);
         }},
        {QStringLiteral("cobb"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(3, 6), QPointF(13, 3));
             p.drawLine(QPointF(3, 18), QPointF(13, 21));
             p.setPen(QPen(a, 1.4, Qt::DashLine));
             p.drawLine(QPointF(8, 4.5), QPointF(20, 12));
             p.drawLine(QPointF(8, 19.5), QPointF(20, 12));
         }},
        {QStringLiteral("ellipse"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QRectF(3, 6, 18, 12));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(12, 12));
         }},
        {QStringLiteral("rectangle"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(4, 6, 16, 12));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(12, 12));
         }},
        {QStringLiteral("probe"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(12, 2), QPointF(12, 8));
             p.drawLine(QPointF(12, 16), QPointF(12, 22));
             p.drawLine(QPointF(2, 12), QPointF(8, 12));
             p.drawLine(QPointF(16, 12), QPointF(22, 12));
             p.setBrush(a);
             p.setPen(Qt::NoPen);
             p.drawEllipse(QPointF(12, 12), 2.2, 2.2);
         }},
        {QStringLiteral("arrow"), [](QPainter& p, const QColor&, const QColor&) {
             arrowLine(p, {20, 20}, {5, 5}, 6);
         }},
        {QStringLiteral("text"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(5, 5), QPointF(19, 5));
             p.drawLine(QPointF(12, 5), QPointF(12, 19));
             p.drawLine(QPointF(9, 19), QPointF(15, 19));
             p.setPen(QPen(a, 1.6));
             p.drawLine(QPointF(17, 14), QPointF(21, 14));
         }},
        {QStringLiteral("bidim"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(3, 12), QPointF(21, 12));
             p.drawLine(QPointF(3, 10), QPointF(3, 14));
             p.drawLine(QPointF(21, 10), QPointF(21, 14));
             p.setPen(QPen(a, 1.8));
             p.drawLine(QPointF(12, 5), QPointF(12, 19));
             p.drawLine(QPointF(10, 5), QPointF(14, 5));
             p.drawLine(QPointF(10, 19), QPointF(14, 19));
         }},
        {QStringLiteral("plane_oblique"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Imagem com a linha oblíqua desenhada e o plano inclinado saindo dela
             p.drawRect(QRectF(3, 5, 14, 14));
             QPolygonF pl;
             pl << QPointF(6, 18) << QPointF(15, 6) << QPointF(21, 9) << QPointF(12, 21);
             QColor fill = a;
             fill.setAlpha(90);
             p.setBrush(fill);
             p.setPen(QPen(a, 1.4));
             p.drawPolygon(pl);
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(6, 18), QPointF(15, 6));
             Q_UNUSED(fg);
         }},
        {QStringLiteral("rotate"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Seta circular em volta de um eixo vertical
             p.setPen(QPen(fg, 1.4, Qt::DashLine));
             p.drawLine(QPointF(12, 2), QPointF(12, 22));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(3, 7, 18, 10), 200 * 16, 300 * 16);
             QPolygonF head;
             head << QPointF(4.5, 15.5) << QPointF(2.5, 10.5) << QPointF(8, 12.5);
             p.setBrush(a);
             p.setPen(Qt::NoPen);
             p.drawPolygon(head);
         }},
        {QStringLiteral("polygon"), [](QPainter& p, const QColor&, const QColor& a) {
             const QPointF v[] = {{4, 9}, {11, 3.5}, {20, 7}, {18.5, 18}, {8, 20}};
             QColor fill = a;
             fill.setAlpha(70);
             p.setBrush(fill);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawPolygon(v, 5);
             p.setBrush(Qt::NoBrush);
             for (const QPointF& q : v)
                 p.drawEllipse(q, 1.2, 1.2);
         }},
        {QStringLiteral("polyline"), [](QPainter& p, const QColor&, const QColor& a) {
             const QPointF v[] = {{3, 19}, {8, 8}, {14, 15}, {21, 4}};
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawPolyline(v, 4);
             for (const QPointF& q : v)
                 p.drawEllipse(q, 1.2, 1.2);
         }},
        {QStringLiteral("magnifier"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(3, 3, 18, 18));
             p.setPen(QPen(a, 1.8));
             p.drawEllipse(QRectF(7, 7, 10, 10));
             p.drawLine(QPointF(15.5, 15.5), QPointF(19, 19));
         }},
        {QStringLiteral("crosshair"), [](QPainter& p, const QColor&, const QColor&) {
             p.setPen(QPen(QColor(230, 70, 70), 1.8));
             p.drawLine(QPointF(2, 12), QPointF(9, 12));
             p.drawLine(QPointF(15, 12), QPointF(22, 12));
             p.setPen(QPen(QColor(80, 140, 255), 1.8));
             p.drawLine(QPointF(12, 2), QPointF(12, 9));
             p.drawLine(QPointF(12, 15), QPointF(12, 22));
         }},
        {QStringLiteral("scroll"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Pilha de cortes com seta para cima e para baixo
             for (int i = 0; i < 3; ++i) {
                 QPainterPath s;
                 const double y = 14 - i * 4;
                 s.moveTo(2, y + 3); s.lineTo(7, y); s.lineTo(15, y); s.lineTo(10, y + 3); s.closeSubpath();
                 QColor fill = fg;
                 fill.setAlpha(70);
                 p.fillPath(s, i == 1 ? a : fill);
                 p.drawPath(s);
             }
             p.setPen(QPen(fg, 1.8));
             arrowLine(p, {19.5, 12}, {19.5, 3}, 3);
             arrowLine(p, {19.5, 12}, {19.5, 21}, 3);
         }},
        {QStringLiteral("layout"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(3, 3, 18, 18));
             p.drawLine(QPointF(12, 3), QPointF(12, 21));
             p.drawLine(QPointF(3, 12), QPointF(21, 12));
             p.fillRect(QRectF(4, 4, 7, 7), a);
         }},
        {QStringLiteral("sync"), [](QPainter& p, const QColor&, const QColor&) {
             p.drawArc(QRectF(4, 4, 16, 16), 30 * 16, 150 * 16);
             p.drawArc(QRectF(4, 4, 16, 16), 210 * 16, 150 * 16);
             p.drawLine(QPointF(4.6, 9.5), QPointF(4.4, 13.8));
             p.drawLine(QPointF(4.6, 9.5), QPointF(8.3, 11.5));
             p.drawLine(QPointF(19.4, 14.5), QPointF(19.6, 10.2));
             p.drawLine(QPointF(19.4, 14.5), QPointF(15.7, 12.5));
         }},
        {QStringLiteral("tags"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath t;
             t.moveTo(3, 4); t.lineTo(12, 4); t.lineTo(21, 13); t.lineTo(13, 21); t.lineTo(3, 11); t.closeSubpath();
             p.drawPath(t);
             p.setBrush(a);
             p.drawEllipse(QPointF(7.5, 8.5), 1.6, 1.6);
         }},
        {QStringLiteral("presets"), [](QPainter& p, const QColor& fg, const QColor&) {
             // Escala de cinza (janelas predefinidas)
             p.drawRect(QRectF(3, 5, 18, 14));
             for (int i = 0; i < 4; ++i) {
                 const int g = 40 + i * 60;
                 p.fillRect(QRectF(3.5 + i * 4.3, 5.5, 4.3, 13), QColor(g, g, g));
             }
             p.setPen(QPen(fg, 1.6));
             p.setBrush(Qt::NoBrush);
             p.drawRect(QRectF(3, 5, 18, 14));
         }},
        {QStringLiteral("mammo"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(11, 3), QPointF(11, 21));
             p.drawArc(QRectF(1, 5, 9, 14), 90 * 16, 180 * 16);
             p.drawLine(QPointF(5.5, 5), QPointF(10, 5));
             p.drawLine(QPointF(5.5, 19), QPointF(10, 19));
             p.drawArc(QRectF(14, 5, 9, 14), -90 * 16, 180 * 16);
             p.drawLine(QPointF(13, 5), QPointF(18.5, 5));
             p.drawLine(QPointF(13, 19), QPointF(18.5, 19));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(6, 12));
         }},
        {QStringLiteral("prior"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawArc(QRectF(4, 4, 16, 16), 120 * 16, 300 * 16);
             p.drawLine(QPointF(3.5, 5.5), QPointF(4.4, 9.4));
             p.drawLine(QPointF(4.4, 9.4), QPointF(8.3, 8.6));
             p.setPen(QPen(a, 1.8));
             p.drawLine(QPointF(12, 12), QPointF(12, 7.5));
             p.drawLine(QPointF(12, 12), QPointF(15, 14));
         }},
        {QStringLiteral("mpr"), [](QPainter& p, const QColor&, const QColor&) {
             p.setPen(QPen(QColor(230, 70, 70), 1.6));
             p.drawRect(QRectF(3, 9, 12, 12));        // axial
             p.setPen(QPen(QColor(80, 140, 255), 1.6));
             p.drawRect(QRectF(9, 3, 12, 12));        // coronal
             p.setPen(QPen(QColor(240, 200, 60), 1.6));
             p.drawLine(QPointF(3, 9), QPointF(9, 3));
             p.drawLine(QPointF(15, 21), QPointF(21, 15));
         }},
        {QStringLiteral("slab"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Placa espessa (vários cortes somados) com chave indicando a espessura
             for (int i = 0; i < 4; ++i) {
                 QPainterPath s;
                 const double y = 15 - i * 3;
                 s.moveTo(2, y + 4); s.lineTo(8, y); s.lineTo(17, y); s.lineTo(11, y + 4); s.closeSubpath();
                 QColor fill = i == 0 || i == 3 ? a : fg;
                 fill.setAlpha(i == 0 || i == 3 ? 255 : 70);
                 p.fillPath(s, fill);
                 p.drawPath(s);
             }
             p.drawLine(QPointF(20, 6), QPointF(20, 19));
             p.drawLine(QPointF(18.5, 6), QPointF(21.5, 6));
             p.drawLine(QPointF(18.5, 19), QPointF(21.5, 19));
         }},
        {QStringLiteral("freehand"), [](QPainter& p, const QColor&, const QColor& a) {
             // Contorno irregular fechado, traçado à mão, com um lápis
             QPainterPath blob;
             blob.moveTo(4, 13);
             blob.cubicTo(3, 6, 10, 3, 14, 6);
             blob.cubicTo(18, 8, 21, 7, 20, 13);
             blob.cubicTo(19, 19, 13, 17, 10, 20);
             blob.cubicTo(6, 22, 5, 17, 4, 13);
             p.drawPath(blob);
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(15, 16), QPointF(21, 22));
         }},
        {QStringLiteral("newwindow"), [](QPainter& p, const QColor&, const QColor& a) {
             // Duas janelas sobrepostas, com "+"
             p.drawRect(QRectF(2, 7, 13, 11));
             p.drawLine(QPointF(2, 10), QPointF(15, 10));
             p.drawRect(QRectF(8, 3, 13, 11));
             p.drawLine(QPointF(8, 6), QPointF(21, 6));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(18, 15), QPointF(18, 22));
             p.drawLine(QPointF(14.5, 18.5), QPointF(21.5, 18.5));
         }},
        {QStringLiteral("headalign"), [](QPainter& p, const QColor&, const QColor& a) {
             // Crânio visto de cima, inclinado, com a linha média tracejada vertical
             p.save();
             p.translate(12, 12);
             p.rotate(-12);
             p.drawEllipse(QPointF(0, 0), 7.5, 9.5);
             p.restore();
             p.setPen(QPen(a, 1.8, Qt::DashLine, Qt::RoundCap));
             p.drawLine(QPointF(12, 1), QPointF(12, 23));
         }},
        {QStringLiteral("ruler"), [](QPainter& p, const QColor&, const QColor& a) {
             // Régua inclinada com uma marca de passo (medida guiada)
             p.save();
             p.translate(12, 12);
             p.rotate(-35);
             p.drawRect(QRectF(-10, -3.5, 20, 7));
             for (int k = 0; k < 5; ++k)
                 p.drawLine(QPointF(-7 + k * 3.5, -3.5), QPointF(-7 + k * 3.5, k % 2 == 0 ? 0.5 : -1));
             p.restore();
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(15, 19), QPointF(17.5, 21.5));
             p.drawLine(QPointF(17.5, 21.5), QPointF(22, 16));
         }},
        {QStringLiteral("calc"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRoundedRect(QRectF(5, 2, 14, 20), 2, 2);
             p.drawRect(QRectF(7.5, 4.5, 9, 4));
             for (int r = 0; r < 3; ++r)
                 for (int c = 0; c < 3; ++c)
                     p.drawPoint(QPointF(8.5 + c * 3.5, 12 + r * 3.3));
             p.setPen(QPen(a, 1.6));
             p.drawLine(QPointF(10, 6.5), QPointF(15, 6.5));
         }},
        {QStringLiteral("report"), [](QPainter& p, const QColor&, const QColor& a) {
             // Folha com linhas de texto
             QPainterPath page;
             page.moveTo(5, 2);
             page.lineTo(15, 2);
             page.lineTo(19, 6);
             page.lineTo(19, 22);
             page.lineTo(5, 22);
             page.closeSubpath();
             p.drawPath(page);
             p.setPen(QPen(a, 1.6));
             for (int i = 0; i < 4; ++i)
                 p.drawLine(QPointF(8, 9 + i * 3.3), QPointF(i == 3 ? 12 : 16, 9 + i * 3.3));
         }},
        {QStringLiteral("recist"), [](QPainter& p, const QColor&, const QColor& a) {
             // Gráfico de evolução (lesões ao longo do tempo)
             p.drawLine(QPointF(3, 3), QPointF(3, 21));
             p.drawLine(QPointF(3, 21), QPointF(21, 21));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             const QPointF pts[] = {QPointF(5, 8), QPointF(10, 12), QPointF(15, 11), QPointF(20, 17)};
             p.drawPolyline(pts, 4);
         }},
        {QStringLiteral("privacy"), [](QPainter& p, const QColor&, const QColor& a) {
             // Olho cortado
             QPainterPath eye;
             eye.moveTo(2, 12);
             eye.quadTo(12, 3, 22, 12);
             eye.quadTo(12, 21, 2, 12);
             p.drawPath(eye);
             p.drawEllipse(QPointF(12, 12), 3.2, 3.2);
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(4, 20), QPointF(20, 4));
         }},
        {QStringLiteral("volume3d"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath top, left, right;
             top.moveTo(12, 3); top.lineTo(20, 7.5); top.lineTo(12, 12); top.lineTo(4, 7.5); top.closeSubpath();
             left.moveTo(4, 7.5); left.lineTo(12, 12); left.lineTo(12, 21); left.lineTo(4, 16.5); left.closeSubpath();
             right.moveTo(20, 7.5); right.lineTo(12, 12); right.lineTo(12, 21); right.lineTo(20, 16.5); right.closeSubpath();
             p.fillPath(top, a.lighter(130));
             p.fillPath(left, a);
             p.fillPath(right, a.darker(150));
             p.drawPath(top);
             p.drawPath(left);
             p.drawPath(right);
         }},
        {QStringLiteral("orbit"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Plano inclinado com uma órbita (elipse com seta) em volta: oblíquo orbital
             QPolygonF pl;
             pl << QPointF(6, 9) << QPointF(18, 7) << QPointF(18, 16) << QPointF(6, 18);
             QColor fill = a;
             fill.setAlpha(90);
             p.setBrush(fill);
             p.setPen(QPen(fg, 1.2));
             p.drawPolygon(pl);
             p.setBrush(Qt::NoBrush);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(1.5, 8, 21, 9), 200 * 16, 300 * 16);
             QPolygonF head;
             head << QPointF(2.5, 15.5) << QPointF(1, 11) << QPointF(5.5, 12.5);
             p.setBrush(a);
             p.setPen(Qt::NoPen);
             p.drawPolygon(head);
         }},
        {QStringLiteral("vertebra"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Três corpos vertebrais empilhados, o do meio rotulado
             for (int i = 0; i < 3; ++i) {
                 const QRectF body(4, 2.5 + i * 7, 9, 5);
                 p.setPen(QPen(fg, 1.3));
                 p.setBrush(i == 1 ? a : Qt::NoBrush);
                 p.drawRoundedRect(body, 1.5, 1.5);
                 p.drawLine(QPointF(13, body.center().y()), QPointF(15.5, body.center().y()));
             }
             p.setPen(QPen(a, 1.6, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(17, 12), QPointF(21, 9.5));
             p.drawLine(QPointF(17, 12), QPointF(21, 14.5));
         }},
        {QStringLiteral("key_image"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Moldura de imagem com uma estrela (marcada como chave)
             p.setPen(QPen(fg, 1.5));
             p.setBrush(Qt::NoBrush);
             p.drawRoundedRect(QRectF(3, 5, 15, 13), 1.5, 1.5);
             p.drawLine(QPointF(5, 16), QPointF(9, 11));
             p.drawLine(QPointF(9, 11), QPointF(12, 14));
             QPainterPath star;
             const QPointF c(17, 7.5);
             for (int i = 0; i < 10; ++i) {
                 const double r = i % 2 ? 2.4 : 5.6, ang = -M_PI / 2 + i * M_PI / 5;
                 const QPointF q = c + QPointF(r * std::cos(ang), r * std::sin(ang));
                 i ? star.lineTo(q) : star.moveTo(q);
             }
             star.closeSubpath();
             p.setPen(QPen(fg, 1));
             p.fillPath(star, a);
             p.drawPath(star);
         }},
        {QStringLiteral("lesion"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Lesão irregular com eixo longo e eixo curto perpendicular
             QPainterPath les;
             les.moveTo(5, 12);
             les.cubicTo(5, 6, 11, 4.5, 15, 5.5);
             les.cubicTo(20, 6.5, 20.5, 11, 19.5, 14);
             les.cubicTo(18.5, 18, 13, 19.5, 9.5, 18.5);
             les.cubicTo(6, 17.5, 5, 15, 5, 12);
             les.closeSubpath();
             QColor fill = a;
             fill.setAlpha(90);
             p.fillPath(les, fill);
             p.setPen(QPen(a, 1.4));
             p.drawPath(les);
             p.setPen(QPen(fg, 1.6, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(6, 14.5), QPointF(19, 8.5));
             p.drawLine(QPointF(11, 8), QPointF(13.6, 15.5));
         }},
        {QStringLiteral("liver"), [](QPainter& p, const QColor&, const QColor& a) {
             // Silhueta do fígado (lobo direito grande à esquerda da imagem) com a linha de ressecção
             QPainterPath liver;
             liver.moveTo(3, 9);
             liver.cubicTo(4, 4, 12, 3.5, 21, 6);
             liver.cubicTo(22.5, 6.5, 22, 8.5, 20, 9.5);
             liver.cubicTo(16, 12, 12, 14, 9, 19);
             liver.cubicTo(7.5, 21, 4, 20, 3.2, 16);
             liver.cubicTo(2.6, 13.5, 2.6, 11, 3, 9);
             liver.closeSubpath();
             QColor fill = a;
             fill.setAlpha(110);
             p.fillPath(liver, fill);
             p.drawPath(liver);
             p.setPen(QPen(a, 1.8, Qt::DashLine, Qt::RoundCap));
             p.drawLine(QPointF(13, 3), QPointF(9.5, 20));
         }},
        {QStringLiteral("plane_axial"), [](QPainter& p, const QColor& f, const QColor& a) { planeIcon(p, f, a, 0); }},
        {QStringLiteral("plane_coronal"), [](QPainter& p, const QColor& f, const QColor& a) { planeIcon(p, f, a, 1); }},
        {QStringLiteral("plane_sagittal"), [](QPainter& p, const QColor& f, const QColor& a) { planeIcon(p, f, a, 2); }},
        {QStringLiteral("plane_original"), [](QPainter& p, const QColor&, const QColor& a) {
             // pilha de cortes adquiridos
             for (int i = 0; i < 3; ++i) {
                 QPolygonF s;
                 const double y = 6 + i * 5;
                 s << QPointF(3, y + 4) << QPointF(15, y + 4) << QPointF(21, y) << QPointF(9, y);
                 QColor fill = a;
                 fill.setAlpha(i == 1 ? 230 : 90);
                 p.setBrush(fill);
                 p.drawPolygon(s);
             }
         }},
        {QStringLiteral("settings"), [](QPainter& p, const QColor&, const QColor&) {
             for (int i = 0; i < 8; ++i) {
                 const double ang = i * M_PI / 4;
                 p.drawLine(QPointF(12 + 6.5 * std::cos(ang), 12 + 6.5 * std::sin(ang)),
                            QPointF(12 + 9.5 * std::cos(ang), 12 + 9.5 * std::sin(ang)));
             }
             p.drawEllipse(QPointF(12, 12), 6.5, 6.5);
             p.drawEllipse(QPointF(12, 12), 2.5, 2.5);
         }},
    };
    return t;
}

class VectorIconEngine : public QIconEngine {
public:
    explicit VectorIconEngine(const QString& name, const QString& badge = {}) : m_name(name), m_badge(badge) {}
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State) override
    {
        const auto it = table().find(m_name);
        if (it == table().end())
            return;
        const bool disabled = mode == QIcon::Disabled;
        const QColor fg = disabled ? QColor(110, 110, 110) : QColor(225, 225, 225);
        const QColor accent = disabled ? QColor(90, 90, 90) : QColor(255, 170, 40);
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        p->translate(rect.topLeft());
        p->scale(rect.width() / 24.0, rect.height() / 24.0);
        p->setBackground(QColor(45, 45, 48));
        p->setPen(QPen(fg, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        it->second(*p, fg, accent);
        if (!m_badge.isEmpty()) {   // selo azul no canto (ex.: "D" = ferramenta do botão direito)
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(60, 130, 255));
            p->drawEllipse(QRectF(14, 14, 10, 10));
            QFont f = p->font();
            f.setPixelSize(8);
            f.setBold(true);
            p->setFont(f);
            p->setPen(Qt::white);
            p->drawText(QRectF(14, 14, 10, 10), Qt::AlignCenter, m_badge);
        }
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pm(size);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        paint(&p, QRect(QPoint(0, 0), size), mode, state);
        return pm;
    }
    QIconEngine* clone() const override { return new VectorIconEngine(m_name, m_badge); }

private:
    QString m_name, m_badge;
};

} // namespace

QIcon icons::get(const QString& name)
{
    return QIcon(new VectorIconEngine(name));
}

QIcon icons::withBadge(const QString& name, const QString& badge)
{
    return QIcon(new VectorIconEngine(name, badge));
}

QStringList icons::names()
{
    QStringList out;
    for (const auto& kv : table())
        out << kv.first;
    return out;
}
