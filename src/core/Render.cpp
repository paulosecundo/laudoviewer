#include "Render.h"
#include <algorithm>
#include <cmath>

namespace render {

static QRgb lerp(const QColor& a, const QColor& b, double t)
{
    return qRgb(int(a.red() + (b.red() - a.red()) * t + 0.5), int(a.green() + (b.green() - a.green()) * t + 0.5),
                int(a.blue() + (b.blue() - a.blue()) * t + 0.5));
}

QRgb colormapColor(Colormap map, double t)
{
    switch (map) {
    case Colormap::CurveType: {
        const int k = int(std::lround(t));
        return k == 1 ? qRgb(40, 110, 255) : k == 2 ? qRgb(255, 210, 0) : k == 3 ? qRgb(240, 30, 30) : qRgb(0, 0, 0);
    }
    case Colormap::Hot: {
        t = std::clamp(t, 0.0, 1.0);
        if (t < 1.0 / 3)
            return lerp(QColor(128, 0, 0), QColor(255, 0, 0), t * 3);
        if (t < 2.0 / 3)
            return lerp(QColor(255, 0, 0), QColor(255, 255, 0), t * 3 - 1);
        return lerp(QColor(255, 255, 0), QColor(255, 255, 255), t * 3 - 2);
    }
    case Colormap::Diverging:
        t = std::clamp(t, 0.0, 1.0);
        return t < 0.5 ? lerp(QColor(240, 30, 30), QColor(255, 210, 0), t * 2)
                       : lerp(QColor(255, 210, 0), QColor(40, 110, 255), t * 2 - 1);
    case Colormap::None: break;
    }
    const int g = int(std::clamp(t, 0.0, 1.0) * 255 + 0.5);
    return qRgb(g, g, g);
}

// Mapa colorido sobre a anatomia
static QImage applyColormap(const LoadedImage& img, double center, double width)
{
    QImage out(img.width, img.height, QImage::Format_RGB32);
    width = std::max(1e-6, width);
    const double lo = center - width / 2.0;
    const LoadedImage* under = img.underlay.get();
    if (under && (under->isColor || under->width != img.width || under->height != img.height))
        under = nullptr;
    double ulo = 0, uscale = 0;
    if (under) {
        const double uc = under->hasWindow ? under->windowCenter : under->autoCenter;
        const double uw = std::max(1.0, under->hasWindow ? under->windowWidth : under->autoWidth);
        ulo = uc - uw / 2;
        uscale = 255.0 / uw;
    }
    for (int y = 0; y < img.height; ++y) {
        QRgb* dst = reinterpret_cast<QRgb*>(out.scanLine(y));
        const size_t row = static_cast<size_t>(y) * img.width;
        for (int x = 0; x < img.width; ++x) {
            const float v = img.pixels[row + x];
            bool background = std::isnan(v);
            QRgb c = 0;
            if (!background) {
                if (img.colormap == Colormap::CurveType) {
                    c = colormapColor(img.colormap, v);
                    background = std::lround(v) < 1 || std::lround(v) > 3;
                } else if (img.colormap == Colormap::Hot && v <= lo) {
                    background = true;  // abaixo da janela: só a anatomia
                } else {
                    c = colormapColor(img.colormap, (v - lo) / width);
                }
            }
            if (background) {
                int g = 0;
                if (under) {
                    const double u = (under->pixels[row + x] - ulo) * uscale;
                    g = u > 0 ? (u < 255 ? int(u + 0.5) : 255) : 0;
                    if (under->monochrome1)
                        g = 255 - g;
                }
                c = qRgb(g, g, g);
            }
            dst[x] = c;
        }
    }
    return out;
}

QImage applyWindow(const LoadedImage& img, double center, double width, bool invert)
{
    if (img.isColor) {
        if (!invert)
            return img.color;
        QImage c = img.color.copy();
        c.invertPixels();
        return c;
    }

    if (img.colormap != Colormap::None)
        return applyColormap(img, center, width);

    QImage out(img.width, img.height, QImage::Format_Grayscale8);
    width = std::max(1.0, width);
    const float lo = static_cast<float>(center - width / 2.0);
    const float scale = static_cast<float>(255.0 / width);
    // MONOCHROME1: valores altos são escuros
    const bool inv = invert != img.monochrome1;
    for (int y = 0; y < img.height; ++y) {
        uchar* dst = out.scanLine(y);
        const float* src = img.pixels.data() + static_cast<size_t>(y) * img.width;
        for (int x = 0; x < img.width; ++x) {
            float v = (src[x] - lo) * scale;
            v = v > 0.f ? (v > 255.f ? 255.f : v) : 0.f;   // NaN vira 0
            const uchar u = static_cast<uchar>(v + 0.5f);
            dst[x] = inv ? uchar(255 - u) : u;
        }
    }
    return out;
}

QImage thumbnail(const LoadedImage& img, int size)
{
    const double c = img.hasWindow ? img.windowCenter : img.autoCenter;
    const double w = img.hasWindow ? img.windowWidth : img.autoWidth;
    QImage full = applyWindow(img, c, w, false);
    return full.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

} // namespace render
