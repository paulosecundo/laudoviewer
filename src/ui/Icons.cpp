#include "Icons.h"

#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QtMath>
#include <algorithm>
#include <array>
#include <functional>
#include <map>

namespace {

// Folha com o canto dobrado
void pagePath(QPainter& p)
{
    QPainterPath page;
    page.moveTo(5, 2); page.lineTo(14, 2); page.lineTo(19, 7); page.lineTo(19, 22); page.lineTo(5, 22); page.closeSubpath();
    p.drawPath(page);
    p.drawPolyline(QPolygonF({QPointF(14, 2), QPointF(14, 7), QPointF(19, 7)}));
}

// Setas circulares pequenas no canto (sincronizar)
void syncMark(QPainter& p, const QColor& a)
{
    p.save();
    p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(13, 13, 9, 9), 20 * 16, 140 * 16);
    p.drawArc(QRectF(13, 13, 9, 9), 200 * 16, 140 * 16);
    p.drawLine(QPointF(21.5, 16.3), QPointF(22.5, 13.5));
    p.drawLine(QPointF(13.5, 18.7), QPointF(12.5, 21.5));
    p.restore();
}

// Pilha de cortes com um rótulo (MIP, min, ADC...)
void slabLabel(QPainter& p, const QColor& a, const QString& label)
{
    p.save();
    p.setPen(QPen(p.pen().color(), 1.2));
    for (int i = 0; i < 3; ++i)
        p.drawLine(QPointF(4 + i * 2, 4 + i * 2.5), QPointF(20 - i * 2, 4 + i * 2.5));
    QFont f = p.font();
    f.setPixelSize(label.size() > 2 ? 8 : 11);
    f.setBold(true);
    p.setFont(f);
    p.setPen(a);
    p.drawText(QRectF(0, 10, 24, 13), Qt::AlignCenter, label);
    p.restore();
}

// Grade R × C (layouts)
void gridIcon(QPainter& p, const QColor& a, int rows, int cols)
{
    p.drawRect(QRectF(2, 3, 20, 18));
    p.save();
    p.setPen(QPen(a, 1.4));
    for (int c = 1; c < cols; ++c)
        p.drawLine(QPointF(2 + 20.0 * c / cols, 3), QPointF(2 + 20.0 * c / cols, 21));
    for (int r = 1; r < rows; ++r)
        p.drawLine(QPointF(2, 3 + 18.0 * r / rows), QPointF(22, 3 + 18.0 * r / rows));
    p.restore();
}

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
        {QStringLiteral("swivel"), [](QPainter& p, const QColor& fg, const QColor& a) {
             // Pivotar: plano inclinado preso num ponto fixo (alvo), com seta curva de giro em volta do ponto
             QPolygonF pl;
             pl << QPointF(4, 8) << QPointF(17, 5) << QPointF(20, 16) << QPointF(7, 19);
             QColor fill = a;
             fill.setAlpha(70);
             p.setBrush(fill);
             p.setPen(QPen(fg, 1.2));
             p.drawPolygon(pl);
             const QPointF c(12, 12);
             p.setBrush(a);
             p.setPen(Qt::NoPen);
             p.drawEllipse(c, 2.2, 2.2);
             p.setBrush(Qt::NoBrush);
             p.setPen(QPen(a, 1.2));
             p.drawEllipse(c, 4.2, 4.2);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(1.5, 1.5, 21, 21), 30 * 16, 120 * 16);
             QPolygonF head;
             head << QPointF(2.2, 9.5) << QPointF(1.5, 4.8) << QPointF(5.6, 7.2);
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
        // ---- arquivos
        {QStringLiteral("file"), [](QPainter& p, const QColor&, const QColor& a) {
             pagePath(p);
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(12, 10), QPointF(12, 18));
             p.drawLine(QPointF(8.5, 14.5), QPointF(12, 18));
             p.drawLine(QPointF(15.5, 14.5), QPointF(12, 18));
         }},
        {QStringLiteral("cd"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(12, 12), 9.5, 9.5);
             p.drawEllipse(QPointF(12, 12), 2.5, 2.5);
             p.setPen(QPen(a, 1.6));
             p.drawArc(QRectF(5.5, 5.5, 13, 13), 100 * 16, 70 * 16);
         }},
        {QStringLiteral("zip"), [](QPainter& p, const QColor&, const QColor& a) {
             pagePath(p);
             p.setPen(QPen(a, 1.6));
             for (int i = 0; i < 4; ++i)
                 p.drawLine(QPointF(i % 2 ? 10 : 12, 4 + i * 3), QPointF(i % 2 ? 12 : 14, 4 + i * 3));
             p.drawRect(QRectF(9.5, 15, 5, 4));
         }},
        {QStringLiteral("home"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawPolyline(QPolygonF({QPointF(3, 12), QPointF(12, 4), QPointF(21, 12)}));
             p.drawPolyline(QPolygonF({QPointF(6, 10), QPointF(6, 20), QPointF(18, 20), QPointF(18, 10)}));
             p.setPen(QPen(a, 1.8));
             p.drawRect(QRectF(10, 14, 4, 6));
         }},
        {QStringLiteral("close_study"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(3, 5, 14, 13));
             p.drawLine(QPointF(3, 9), QPointF(17, 9));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(15, 14), QPointF(21, 20));
             p.drawLine(QPointF(21, 14), QPointF(15, 20));
         }},
        {QStringLiteral("close_all"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(6, 3, 13, 11));
             p.drawRect(QRectF(3, 7, 13, 11));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(15, 14), QPointF(21, 20));
             p.drawLine(QPointF(21, 14), QPointF(15, 20));
         }},
        {QStringLiteral("anonymize"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(12, 8), 4, 4);
             p.drawArc(QRectF(4, 14, 16, 12), 0, 180 * 16);
             p.setPen(QPen(a, 3, Qt::SolidLine, Qt::FlatCap));
             p.drawLine(QPointF(6, 8), QPointF(18, 8));
         }},
        {QStringLiteral("import"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QRectF(4, 11, 12, 4));
             p.drawLine(QPointF(4, 13), QPointF(4, 19));
             p.drawLine(QPointF(16, 13), QPointF(16, 19));
             p.drawArc(QRectF(4, 17, 12, 4), 180 * 16, 180 * 16);
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(19, 2), QPointF(19, 10));
             p.drawLine(QPointF(16, 7), QPointF(19, 10));
             p.drawLine(QPointF(22, 7), QPointF(19, 10));
         }},
        {QStringLiteral("export_image"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 6, 14, 14));
             p.drawPolyline(QPolygonF({QPointF(4, 18), QPointF(8, 12), QPointF(11, 16), QPointF(13, 14), QPointF(15, 18)}));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(14, 9), QPointF(21, 2));
             p.drawLine(QPointF(16, 2), QPointF(21, 2));
             p.drawLine(QPointF(21, 2), QPointF(21, 7));
         }},
        {QStringLiteral("video"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(3, 4, 18, 16));
             for (int i = 0; i < 4; ++i) {
                 p.drawPoint(QPointF(5, 6.5 + i * 3.8));
                 p.drawPoint(QPointF(19, 6.5 + i * 3.8));
             }
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawPolygon(QPolygonF({QPointF(9.5, 8), QPointF(15.5, 12), QPointF(9.5, 16)}));
         }},
        {QStringLiteral("copy"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRoundedRect(QRectF(8, 3, 12, 14), 1.5, 1.5);
             p.setPen(QPen(a, 1.8));
             p.drawRoundedRect(QRectF(4, 7, 12, 14), 1.5, 1.5);
         }},
        {QStringLiteral("paste"), [](QPainter& p, const QColor&, const QColor& a) {
             // Prancheta com uma elipse (medida colada)
             p.drawRoundedRect(QRectF(4, 4, 16, 18), 2, 2);
             p.drawRect(QRectF(9, 2, 6, 4));
             p.setPen(QPen(a, 1.8));
             p.drawEllipse(QRectF(7.5, 10, 9, 7));
         }},
        {QStringLiteral("keyboard"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRoundedRect(QRectF(2, 6, 20, 12), 2, 2);
             for (int r = 0; r < 2; ++r)
                 for (int c = 0; c < 5; ++c)
                     p.drawPoint(QPointF(5 + c * 3.5, 9.5 + r * 3));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(8, 15.5), QPointF(16, 15.5));
         }},
        {QStringLiteral("exit"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawPolyline(QPolygonF({QPointF(13, 7), QPointF(13, 3), QPointF(4, 3), QPointF(4, 21), QPointF(13, 21), QPointF(13, 17)}));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(9, 12), QPointF(21, 12));
             p.drawLine(QPointF(17, 8), QPointF(21, 12));
             p.drawLine(QPointF(17, 16), QPointF(21, 12));
         }},
        {QStringLiteral("save"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath d;
             d.moveTo(3, 3); d.lineTo(17, 3); d.lineTo(21, 7); d.lineTo(21, 21); d.lineTo(3, 21); d.closeSubpath();
             p.drawPath(d);
             p.drawRect(QRectF(7, 3, 9, 6));
             p.setPen(QPen(a, 1.8));
             p.drawRect(QRectF(6.5, 13, 11, 8));
         }},
        // ---- ações genéricas
        {QStringLiteral("options"), [](QPainter& p, const QColor&, const QColor& a) {
             for (int i = 0; i < 3; ++i)
                 p.drawLine(QPointF(3, 6 + i * 6), QPointF(21, 6 + i * 6));
             p.setPen(QPen(a, 1.8));
             p.setBrush(QColor(45, 45, 48));
             p.drawEllipse(QPointF(8, 6), 2.3, 2.3);
             p.drawEllipse(QPointF(16, 12), 2.3, 2.3);
             p.drawEllipse(QPointF(10, 18), 2.3, 2.3);
         }},
        {QStringLiteral("undo"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath c;
             c.moveTo(6, 10);
             c.cubicTo(10, 4, 20, 6, 20, 13);
             c.cubicTo(20, 18, 15, 20, 11, 19);
             p.drawPath(c);
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(6, 10), QPointF(5, 4));
             p.drawLine(QPointF(6, 10), QPointF(12, 10.5));
         }},
        {QStringLiteral("trash"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(4, 6), QPointF(20, 6));
             p.drawPolyline(QPolygonF({QPointF(9, 6), QPointF(9, 3), QPointF(15, 3), QPointF(15, 6)}));
             p.drawPolyline(QPolygonF({QPointF(6, 6), QPointF(7, 21), QPointF(17, 21), QPointF(18, 6)}));
             p.setPen(QPen(a, 1.6));
             p.drawLine(QPointF(10, 10), QPointF(10, 18));
             p.drawLine(QPointF(14, 10), QPointF(14, 18));
         }},
        {QStringLiteral("info"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(12, 12), 9.5, 9.5);
             p.setPen(QPen(a, 2.4, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(12, 7.5));
             p.drawLine(QPointF(12, 11), QPointF(12, 17));
         }},
        {QStringLiteral("license"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(8, 12), 4.5, 4.5);
             p.drawLine(QPointF(12.5, 12), QPointF(21, 12));
             p.drawLine(QPointF(18, 12), QPointF(18, 16));
             p.drawLine(QPointF(21, 12), QPointF(21, 15));
             p.setPen(QPen(a, 2.2));
             p.drawPoint(QPointF(8, 12));
         }},
        {QStringLiteral("histogram"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(3, 21), QPointF(21, 21));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             const double h[] = {4, 9, 14, 11, 6};
             for (int i = 0; i < 5; ++i)
                 p.drawRect(QRectF(4 + i * 3.4, 20 - h[i], 2.6, h[i]));
         }},
        // ---- visualizar
        {QStringLiteral("invert"), [](QPainter& p, const QColor& fg, const QColor& a) {
             p.drawRect(QRectF(3, 3, 18, 18));
             p.setPen(Qt::NoPen);
             p.setBrush(fg);
             p.drawPolygon(QPolygonF({QPointF(3, 3), QPointF(21, 3), QPointF(3, 21)}));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(12, 15), QPointF(18, 9));
         }},
        {QStringLiteral("reset_view"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawArc(QRectF(4, 4, 16, 16), 60 * 16, 290 * 16);
             p.drawLine(QPointF(16, 5.1), QPointF(16.5, 1.5));
             p.drawLine(QPointF(16, 5.1), QPointF(19.5, 6));
             p.setPen(QPen(a, 2.6, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(12, 12));
         }},
        {QStringLiteral("rotate_cw"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(4, 9, 11, 11));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(8, 3, 12, 12), 90 * 16, -90 * 16);
             p.drawLine(QPointF(20, 9), QPointF(17.5, 6.5));
             p.drawLine(QPointF(20, 9), QPointF(22, 6));
         }},
        {QStringLiteral("rotate_ccw"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(9, 9, 11, 11));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(4, 3, 12, 12), 90 * 16, 90 * 16);
             p.drawLine(QPointF(4, 9), QPointF(6.5, 6.5));
             p.drawLine(QPointF(4, 9), QPointF(2, 6));
         }},
        {QStringLiteral("flip_h"), [](QPainter& p, const QColor& fg, const QColor& a) {
             p.drawPolygon(QPolygonF({QPointF(10, 5), QPointF(10, 19), QPointF(3, 19)}));
             p.setBrush(a);
             p.setPen(QPen(a, 1.4));
             p.drawPolygon(QPolygonF({QPointF(14, 5), QPointF(14, 19), QPointF(21, 19)}));
             p.setPen(QPen(fg, 1.4, Qt::DashLine));
             p.drawLine(QPointF(12, 2), QPointF(12, 22));
         }},
        {QStringLiteral("flip_v"), [](QPainter& p, const QColor& fg, const QColor& a) {
             p.drawPolygon(QPolygonF({QPointF(5, 10), QPointF(19, 10), QPointF(19, 3)}));
             p.setBrush(a);
             p.setPen(QPen(a, 1.4));
             p.drawPolygon(QPolygonF({QPointF(5, 14), QPointF(19, 14), QPointF(19, 21)}));
             p.setPen(QPen(fg, 1.4, Qt::DashLine));
             p.drawLine(QPointF(2, 12), QPointF(22, 12));
         }},
        {QStringLiteral("cine"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(12, 12), 9.5, 9.5);
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawPolygon(QPolygonF({QPointF(9.5, 7.5), QPointF(17, 12), QPointF(9.5, 16.5)}));
         }},
        {QStringLiteral("sync_wl"), [](QPainter& p, const QColor& fg, const QColor& a) {
             p.drawEllipse(QPointF(10, 10), 7, 7);
             p.setPen(Qt::NoPen);
             p.setBrush(fg);
             p.drawPie(QRectF(3, 3, 14, 14), 90 * 16, 180 * 16);
             syncMark(p, a);
         }},
        {QStringLiteral("sync_here"), [](QPainter& p, const QColor&, const QColor& a) {
             for (double y : {4.0, 8.0, 12.0})
                 p.drawLine(QPointF(3, y), QPointF(9, y));
             for (double y : {8.0, 12.0, 16.0})
                 p.drawLine(QPointF(13, y - 4), QPointF(19, y - 4));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(9, 12), QPointF(13, 4));
             syncMark(p, a);
         }},
        {QStringLiteral("sync_reset"), [](QPainter& p, const QColor&, const QColor& a) {
             for (double y : {4.0, 8.0, 12.0}) {
                 p.drawLine(QPointF(3, y), QPointF(9, y));
                 p.drawLine(QPointF(13, y), QPointF(19, y));
             }
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(9, 18), QPointF(15, 18));
             p.drawLine(QPointF(9, 18), QPointF(11.5, 15.5));
             p.drawLine(QPointF(9, 18), QPointF(11.5, 20.5));
         }},
        {QStringLiteral("sync_zoom"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(9, 9), 5.5, 5.5);
             p.drawLine(QPointF(13, 13), QPointF(15, 15));
             p.drawLine(QPointF(7, 9), QPointF(11, 9));
             p.drawLine(QPointF(9, 7), QPointF(9, 11));
             syncMark(p, a);
         }},
        {QStringLiteral("overlay_text"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 3, 20, 18));
             p.setPen(QPen(a, 1.6, Qt::SolidLine, Qt::RoundCap));
             for (double y : {6.5, 9.0})
                 p.drawLine(QPointF(5, y), QPointF(10, y));
             for (double y : {15.0, 17.5})
                 p.drawLine(QPointF(14, y), QPointF(19, y));
         }},
        {QStringLiteral("swap"), [](QPainter& p, const QColor&, const QColor& a) {
             p.setPen(QPen(a, 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawLine(QPointF(3, 8), QPointF(20, 8));
             p.drawPolyline(QPolygonF({QPointF(15.5, 3.5), QPointF(20, 8), QPointF(15.5, 12.5)}));
             p.drawLine(QPointF(21, 16), QPointF(4, 16));
             p.drawPolyline(QPolygonF({QPointF(8.5, 11.5), QPointF(4, 16), QPointF(8.5, 20.5)}));
         }},
        // cursor: as mesmas setas em branco com contorno escuro, para aparecer sobre qualquer imagem
        {QStringLiteral("swap_cursor"), [](QPainter& p, const QColor&, const QColor&) {
             for (const auto& [color, width] : {std::pair<QColor, double>{QColor(0, 0, 0), 4.6}, {QColor(255, 255, 255), 2.2}}) {
                 p.setPen(QPen(color, width, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                 p.drawLine(QPointF(4, 8), QPointF(19, 8));
                 p.drawPolyline(QPolygonF({QPointF(15.5, 4.5), QPointF(19, 8), QPointF(15.5, 11.5)}));
                 p.drawLine(QPointF(20, 16), QPointF(5, 16));
                 p.drawPolyline(QPolygonF({QPointF(8.5, 12.5), QPointF(5, 16), QPointF(8.5, 19.5)}));
             }
         }},
        {QStringLiteral("series_name"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 2, 20, 20));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawRoundedRect(QRectF(5, 13.5, 14, 5.5), 1.5, 1.5);
         }},
        {QStringLiteral("study_rank"), [](QPainter& p, const QColor&, const QColor&) {
             p.drawRect(QRectF(2, 2, 20, 20));
             p.setPen(Qt::NoPen);
             p.setBrush(QColor(255, 170, 0));
             p.drawRoundedRect(QRectF(5, 5, 14, 5), 1.5, 1.5);
             p.setBrush(QColor(120, 200, 255));
             p.drawRoundedRect(QRectF(5, 13, 10, 4), 1.5, 1.5);
         }},
        {QStringLiteral("ref_lines"), [](QPainter& p, const QColor&, const QColor&) {
             p.drawRect(QRectF(2, 2, 20, 20));
             p.setPen(QPen(QColor(80, 160, 255), 1.8));
             p.drawLine(QPointF(9, 2), QPointF(9, 22));
             p.setPen(QPen(QColor(90, 220, 110), 1.8));
             p.drawLine(QPointF(2, 14), QPointF(22, 14));
         }},
        {QStringLiteral("fullscreen"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(6, 7, 12, 10));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             for (const auto& c : {std::array<double, 4>{2, 2, 1, 1}, {22, 2, -1, 1}, {2, 22, 1, -1}, {22, 22, -1, -1}}) {
                 p.drawLine(QPointF(c[0], c[1]), QPointF(c[0] + 5 * c[2], c[1]));
                 p.drawLine(QPointF(c[0], c[1]), QPointF(c[0], c[1] + 5 * c[3]));
             }
         }},
        {QStringLiteral("maximize"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 2, 20, 20));
             p.drawLine(QPointF(12, 2), QPointF(12, 22));
             p.drawLine(QPointF(2, 12), QPointF(22, 12));
             p.setPen(QPen(a, 1.8));
             p.setBrush(QColor(a.red(), a.green(), a.blue(), 90));
             p.drawRect(QRectF(5, 5, 14, 14));
         }},
        {QStringLiteral("panel_top"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 3, 20, 18));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawRect(QRectF(3, 4, 18, 4));
         }},
        {QStringLiteral("panel_left"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 3, 20, 18));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawRect(QRectF(3, 4, 5, 16));
         }},
        {QStringLiteral("panel_right"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 3, 20, 18));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawRect(QRectF(16, 4, 5, 16));
         }},
        {QStringLiteral("customize"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 4, 20, 6));
             p.drawLine(QPointF(8, 4), QPointF(8, 10));
             p.drawLine(QPointF(14, 4), QPointF(14, 10));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(9, 21), QPointF(19, 13));
             p.drawLine(QPointF(9, 21), QPointF(8, 22));
         }},
        {QStringLiteral("text_under"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRoundedRect(QRectF(7, 2, 10, 10), 2, 2);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(5, 16), QPointF(19, 16));
             p.drawLine(QPointF(8, 20), QPointF(16, 20));
         }},
        // ---- protocolos
        {QStringLiteral("link_prior"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 5, 8, 14));
             p.drawRect(QRectF(14, 5, 8, 14));
             p.setPen(QPen(a, 1.8));
             p.drawRoundedRect(QRectF(7, 10, 5, 4), 2, 2);
             p.drawRoundedRect(QRectF(12, 10, 5, 4), 2, 2);
         }},
        {QStringLiteral("page_next"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(3, 4, 12, 16));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(17, 7), QPointF(22, 12));
             p.drawLine(QPointF(17, 17), QPointF(22, 12));
         }},
        {QStringLiteral("page_prev"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(9, 4, 12, 16));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(7, 7), QPointF(2, 12));
             p.drawLine(QPointF(7, 17), QPointF(2, 12));
         }},
        {QStringLiteral("auto_protocol"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 2, 15, 15));
             p.drawLine(QPointF(9.5, 2), QPointF(9.5, 17));
             p.drawLine(QPointF(2, 9.5), QPointF(17, 9.5));
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawPolygon(QPolygonF({QPointF(17, 11), QPointF(13, 18), QPointF(16.5, 18), QPointF(15, 23), QPointF(21, 15.5),
                                      QPointF(17.5, 15.5), QPointF(19.5, 11)}));
         }},
        // ---- reconstrução
        {QStringLiteral("split"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 9, 7, 7));
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(9, 12.5), QPointF(12, 12.5));
             p.drawLine(QPointF(12, 12.5), QPointF(15, 6));
             p.drawLine(QPointF(12, 12.5), QPointF(15, 19));
             p.drawRect(QRectF(15, 3, 6, 6));
             p.drawRect(QRectF(15, 16, 6, 6));
         }},
        {QStringLiteral("slab_thin"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("1")); }},
        {QStringLiteral("slab_mip"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("MIP")); }},
        {QStringLiteral("slab_minip"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("min")); }},
        {QStringLiteral("slab_avg"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("x̄")); }},
        {QStringLiteral("slab_plus"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("+")); }},
        {QStringLiteral("slab_minus"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("−")); }},
        {QStringLiteral("adc"), [](QPainter& p, const QColor&, const QColor& a) { slabLabel(p, a, QStringLiteral("ADC")); }},
        {QStringLiteral("enhancement"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(3, 3), QPointF(3, 21));
             p.drawLine(QPointF(3, 21), QPointF(21, 21));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             QPainterPath c;
             c.moveTo(4, 19);
             c.cubicTo(8, 18, 8, 6, 12, 6);
             c.cubicTo(15, 6, 17, 10, 21, 12);
             p.drawPath(c);
         }},
        {QStringLiteral("subtraction"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 4, 8, 8));
             p.drawRect(QRectF(14, 4, 8, 8));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(10.5, 8), QPointF(13.5, 8));
             p.drawLine(QPointF(8, 17), QPointF(16, 17));
             p.drawLine(QPointF(8, 20), QPointF(16, 20));
         }},
        {QStringLiteral("subtraction_manual"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRect(QRectF(2, 3, 8, 8));
             p.drawRect(QRectF(14, 3, 8, 8));
             p.setPen(QPen(a, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawLine(QPointF(10.8, 7), QPointF(13.2, 7));
             // setas nos quatro sentidos: ajuste manual
             p.drawLine(QPointF(6, 18), QPointF(18, 18));
             p.drawLine(QPointF(12, 13.5), QPointF(12, 22.5));
             p.drawPolyline(QPolygonF({QPointF(8, 16), QPointF(6, 18), QPointF(8, 20)}));
             p.drawPolyline(QPolygonF({QPointF(16, 16), QPointF(18, 18), QPointF(16, 20)}));
         }},
        {QStringLiteral("color_map"), [](QPainter& p, const QColor&, const QColor&) {
             const QColor c[] = {QColor(230, 70, 60), QColor(250, 200, 50), QColor(70, 190, 90), QColor(70, 130, 240)};
             p.setPen(Qt::NoPen);
             for (int i = 0; i < 4; ++i) {
                 p.setBrush(c[i]);
                 p.drawRect(QRectF(3 + (i % 2) * 9, 3 + (i / 2) * 9, 8.5, 8.5));
             }
         }},
        {QStringLiteral("adjust"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(12, 12), 7, 6);
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             for (const QPointF& q : {QPointF(5, 12), QPointF(19, 12), QPointF(12, 6), QPointF(12, 18)})
                 p.drawRect(QRectF(q.x() - 2, q.y() - 2, 4, 4));
         }},
        {QStringLiteral("reset_planes"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(12, 3), QPointF(12, 21));
             p.drawLine(QPointF(3, 12), QPointF(21, 12));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawArc(QRectF(5, 5, 14, 14), 30 * 16, 300 * 16);
         }},
        // ---- medidas guiadas
        {QStringLiteral("knee"), [](QPainter& p, const QColor&, const QColor& a) {
             // côndilos femorais em corte axial e a linha condilar posterior
             QPainterPath f;
             f.moveTo(3, 8);
             f.cubicTo(3, 3, 11, 3, 12, 7);
             f.cubicTo(13, 3, 21, 3, 21, 8);
             f.cubicTo(21, 13, 17, 15, 12, 15);
             f.cubicTo(7, 15, 3, 13, 3, 8);
             p.drawPath(f);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(2, 18), QPointF(22, 16.5));
             p.drawEllipse(QPointF(12, 8), 1.2, 1.2);
             p.drawEllipse(QPointF(16, 21), 1.2, 1.2);
         }},
        {QStringLiteral("carotid"), [](QPainter& p, const QColor&, const QColor& a) {
             // bifurcação carotídea com estenose na interna
             p.drawLine(QPointF(10, 22), QPointF(10, 13));
             p.drawLine(QPointF(14, 22), QPointF(14, 14));
             p.drawLine(QPointF(10, 13), QPointF(5, 2));
             p.drawLine(QPointF(14, 14), QPointF(9, 2));
             p.drawLine(QPointF(14, 14), QPointF(15, 2));
             p.drawLine(QPointF(17.5, 14), QPointF(19, 2));
             p.drawLine(QPointF(14, 22), QPointF(17.5, 14));
             p.setPen(QPen(a, 2.2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(5.5, 7), QPointF(7.2, 7.4));
             p.drawLine(QPointF(8.6, 7.6), QPointF(7.2, 7.4));
         }},
        {QStringLiteral("kidney"), [](QPainter& p, const QColor&, const QColor& a) {
             QPainterPath k;
             k.moveTo(12, 4);
             k.cubicTo(3, 1, 2, 22, 12, 20);
             k.cubicTo(15, 19.5, 13, 15, 12.5, 12);
             k.cubicTo(13, 9, 15, 5, 12, 4);
             p.drawPath(k);
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawEllipse(QPointF(8.5, 16), 2.2, 2.2);
             p.setPen(QPen(a, 1.4));
             p.drawLine(QPointF(15, 16), QPointF(21, 16));
         }},
        {QStringLiteral("pleural"), [](QPainter& p, const QColor&, const QColor& a) {
             // hemitórax em corte axial com lâmina líquida posterior
             QPainterPath t;
             t.moveTo(12, 4);
             t.cubicTo(3, 4, 2, 12, 3, 16);
             t.cubicTo(4, 20, 8, 21, 12, 20);
             p.drawPath(t);
             QPainterPath t2;
             t2.moveTo(12, 4);
             t2.cubicTo(21, 4, 22, 12, 21, 16);
             t2.cubicTo(20, 20, 16, 21, 12, 20);
             p.drawPath(t2);
             QPainterPath fl;
             fl.moveTo(3.2, 15);
             fl.cubicTo(4, 19, 8, 20.5, 11, 20);
             fl.lineTo(10, 16.5);
             fl.cubicTo(7, 17, 5, 16, 3.2, 15);
             p.setPen(Qt::NoPen);
             p.setBrush(a);
             p.drawPath(fl);
         }},
        {QStringLiteral("update"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawArc(QRectF(3, 3, 18, 18), 40 * 16, 280 * 16);
             p.drawLine(QPointF(18.9, 6.2), QPointF(19.5, 2.5));
             p.drawLine(QPointF(18.9, 6.2), QPointF(15.2, 5.8));
             p.setPen(QPen(a, 2, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(12, 7.5), QPointF(12, 15.5));
             p.drawLine(QPointF(8.8, 12.5), QPointF(12, 15.5));
             p.drawLine(QPointF(15.2, 12.5), QPointF(12, 15.5));
         }},
        {QStringLiteral("ribs"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawLine(QPointF(12, 3), QPointF(12, 21));
             for (int i = 0; i < 4; ++i) {
                 const double y = 5 + i * 4.2;
                 p.drawArc(QRectF(3, y, 9, 6), 90 * 16, 120 * 16);
                 p.drawArc(QRectF(12, y, 9, 6), 90 * 16, -120 * 16);
             }
             p.setPen(QPen(a, 2.4, Qt::SolidLine, Qt::RoundCap));
             p.drawPoint(QPointF(4, 11.5));
         }},
        {QStringLiteral("vertebral_collapse"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawRoundedRect(QRectF(5, 2.5, 11, 5.5), 1, 1);
             p.drawRoundedRect(QRectF(5, 16, 11, 5.5), 1, 1);
             p.setPen(QPen(a, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
             p.drawPolygon(QPolygonF({QPointF(5, 11.5), QPointF(16, 10), QPointF(16, 14), QPointF(5, 13)}));
             p.drawLine(QPointF(20, 9.5), QPointF(20, 14.5));
         }},
        {QStringLiteral("search"), [](QPainter& p, const QColor&, const QColor& a) {
             p.drawEllipse(QPointF(10, 10), 6.2, 6.2);
             p.setPen(QPen(a, 2.6, Qt::SolidLine, Qt::RoundCap));
             p.drawLine(QPointF(15, 15), QPointF(20.5, 20.5));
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
        int gridRows = 0, gridCols = 0;
        if (it == table().end()) {   // "grid_2x3": grade de layout
            const QStringList rc = m_name.startsWith(QLatin1String("grid_")) ? m_name.mid(5).split(QLatin1Char('x')) : QStringList();
            if (rc.size() != 2)
                return;
            gridRows = std::clamp(rc[0].toInt(), 1, 8);
            gridCols = std::clamp(rc[1].toInt(), 1, 8);
        }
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
        if (gridRows > 0)
            gridIcon(*p, accent, gridRows, gridCols);
        else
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
