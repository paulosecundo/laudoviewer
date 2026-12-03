#pragma once
#include <QIcon>
#include <QString>
#include <QStringList>

// Ícones da barra de ferramentas, desenhados em código (vetoriais: nítidos em qualquer tamanho e escala de tela).
// Nomes: open, database, pacs, wl, pan, zoom, length, angle, cobb, ellipse, rectangle, probe, arrow, bidim,
// magnifier, crosshair, scroll, layout, sync, tags, presets, mammo, prior, mpr, volume3d, settings.
namespace icons {

QIcon get(const QString& name);
QStringList names();

} // namespace icons
