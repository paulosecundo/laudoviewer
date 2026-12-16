#include "DisplayOrientation.h"

#include <cmath>

namespace orient {

Vec3 screenToPatient(const Vec3& row, const Vec3& col, const Transform& t, double dx, double dy)
{
    // desfaz o espelho e depois o giro (giro inverso = −θ)
    const double fx = t.flipH ? -dx : dx, fy = t.flipV ? -dy : dy;
    const double th = -t.rotation * M_PI / 180.0;
    const double c = std::round(std::cos(th)), s = std::round(std::sin(th));
    const double ix = fx * c - fy * s, iy = fx * s + fy * c;
    return row * ix + col * iy;
}

Transform standardDisplay(const Vec3& rowIn, const Vec3& colIn)
{
    const Vec3 row = rowIn.normalized(), col = colIn.normalized();
    const Vec3 n = row.cross(col);
    if (row.length() < 0.5 || col.length() < 0.5 || n.length() < 0.5)
        return {};
    // alvo da direita e de baixo da tela, pelo plano principal mais próximo
    Vec3 right, down;
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    if (az >= ax && az >= ay) {          // axial
        right = Vec3(1, 0, 0);           // esquerda do paciente
        down = Vec3(0, 1, 0);            // posterior
    } else if (ay >= ax) {               // coronal
        right = Vec3(1, 0, 0);
        down = Vec3(0, 0, -1);           // pés
    } else {                             // sagital
        right = Vec3(0, 1, 0);           // posterior (anterior à esquerda)
        down = Vec3(0, 0, -1);
    }
    Transform best;
    double bestScore = screenToPatient(row, col, best, 1, 0).dot(right) + screenToPatient(row, col, best, 0, 1).dot(down);
    for (int flip = 0; flip < 2; ++flip)
        for (int rot = 0; rot < 360; rot += 90) {
            Transform t;
            t.rotation = rot;
            t.flipH = flip == 1;
            const double score =
                screenToPatient(row, col, t, 1, 0).dot(right) + screenToPatient(row, col, t, 0, 1).dot(down);
            if (score > bestScore + 1e-6) {   // só troca se ficar melhor: a identidade ganha os empates
                best = t;
                bestScore = score;
            }
        }
    return best;
}

} // namespace orient

int orient::dominantPlane(const Vec3& row, const Vec3& col)
{
    const Vec3 n = row.cross(col);
    if (n.length() < 1e-6)
        return -1;
    const double ax = std::abs(n.x), ay = std::abs(n.y), az = std::abs(n.z);
    if (az >= ax && az >= ay)
        return 0;
    return ay >= ax ? 1 : 2;
}

bool orient::samePlane(bool hasA, const Vec3& rowA, const Vec3& colA, bool hasB, const Vec3& rowB, const Vec3& colB)
{
    const int a = hasA ? dominantPlane(rowA, colA) : -1;
    const int b = hasB ? dominantPlane(rowB, colB) : -1;
    return a == b;
}
