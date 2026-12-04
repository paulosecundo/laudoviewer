#pragma once
#include <QIcon>
#include <QString>
#include <QStringList>

// Ícones da barra de ferramentas, desenhados em código (vetoriais: nítidos em qualquer tamanho e escala de tela).
// Nomes: open, database, pacs, wl, pan, zoom, length, angle, cobb, ellipse, rectangle, probe, arrow, bidim,
// magnifier, crosshair, scroll, layout, sync, tags, presets, mammo, prior, mpr, slab, privacy, volume3d, liver, plane_axial, plane_coronal,
// plane_sagittal, plane_original,
// settings.
namespace icons {

QIcon get(const QString& name);
// Mesmo ícone com um selo azul e uma letra no canto inferior direito
QIcon withBadge(const QString& name, const QString& badge);
QStringList names();

} // namespace icons
