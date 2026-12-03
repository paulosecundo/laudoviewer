#include "Render.h"
#include <algorithm>

namespace render {

QImage applyWindow(const LoadedImage& img, double center, double width, bool invert)
{
    if (img.isColor) {
        if (!invert)
            return img.color;
        QImage c = img.color.copy();
        c.invertPixels();
        return c;
    }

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
            v = v < 0.f ? 0.f : (v > 255.f ? 255.f : v);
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
