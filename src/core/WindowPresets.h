#pragma once
#include <QString>
#include <vector>

struct WindowPreset {
    QString name;
    double width;
    double center;
    QString shortcut; // tecla
};

// Presets de janela padrão para TC (em HU). Tecla 0 = janela original do DICOM.
// Os presets em uso (editáveis) ficam em appSettings().ctPresets.
inline const std::vector<WindowPreset>& defaultCtPresets()
{
    static const std::vector<WindowPreset> presets = {
        {QStringLiteral("Cérebro"), 80, 40, QStringLiteral("1")},
        {QStringLiteral("AVC"), 40, 40, QStringLiteral("2")},
        {QStringLiteral("Partes moles"), 400, 40, QStringLiteral("3")},
        {QStringLiteral("Pulmão"), 1500, -600, QStringLiteral("4")},
        {QStringLiteral("Mediastino"), 350, 50, QStringLiteral("5")},
        {QStringLiteral("Osso"), 2000, 500, QStringLiteral("6")},
        {QStringLiteral("Fígado"), 160, 60, QStringLiteral("7")},
        {QStringLiteral("Angio"), 600, 150, QStringLiteral("8")},
        {QStringLiteral("Ouvido / temporal"), 4000, 700, QStringLiteral("9")},
    };
    return presets;
}
