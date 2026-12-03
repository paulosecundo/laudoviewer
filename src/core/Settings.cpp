#include "Settings.h"
#include <QSettings>

AppSettings& appSettings()
{
    static AppSettings s = AppSettings::load();
    return s;
}

AppSettings AppSettings::load()
{
    AppSettings a;
    QSettings s;
    s.beginGroup(QStringLiteral("preferencias"));
    a.cacheMb = s.value(QStringLiteral("cacheMb"), a.cacheMb).toInt();
    a.autoMammoProtocol = s.value(QStringLiteral("autoMammoProtocol"), a.autoMammoProtocol).toBool();
    a.syncWindowDefault = s.value(QStringLiteral("syncWindow"), a.syncWindowDefault).toBool();
    a.syncZoomDefault = s.value(QStringLiteral("syncZoom"), a.syncZoomDefault).toBool();
    a.smoothInterpolation = s.value(QStringLiteral("smooth"), a.smoothInterpolation).toBool();
    a.showOverlay = s.value(QStringLiteral("overlay"), a.showOverlay).toBool();
    a.magnifierSize = s.value(QStringLiteral("magnifierSize"), a.magnifierSize).toInt();
    a.magnifierFactor = s.value(QStringLiteral("magnifierFactor"), a.magnifierFactor).toDouble();
    const int n = s.beginReadArray(QStringLiteral("presetsTC"));
    if (n > 0) {
        a.ctPresets.clear();
        for (int i = 0; i < n; ++i) {
            s.setArrayIndex(i);
            WindowPreset p;
            p.name = s.value(QStringLiteral("nome")).toString();
            p.width = s.value(QStringLiteral("largura")).toDouble();
            p.center = s.value(QStringLiteral("nivel")).toDouble();
            p.shortcut = QString::number(i + 1);
            if (!p.name.isEmpty() && p.width > 0)
                a.ctPresets.push_back(p);
        }
        if (a.ctPresets.empty())
            a.ctPresets = defaultCtPresets();
    }
    s.endArray();
    s.endGroup();
    return a;
}

void AppSettings::save() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("preferencias"));
    s.setValue(QStringLiteral("cacheMb"), cacheMb);
    s.setValue(QStringLiteral("autoMammoProtocol"), autoMammoProtocol);
    s.setValue(QStringLiteral("syncWindow"), syncWindowDefault);
    s.setValue(QStringLiteral("syncZoom"), syncZoomDefault);
    s.setValue(QStringLiteral("smooth"), smoothInterpolation);
    s.setValue(QStringLiteral("overlay"), showOverlay);
    s.setValue(QStringLiteral("magnifierSize"), magnifierSize);
    s.setValue(QStringLiteral("magnifierFactor"), magnifierFactor);
    s.remove(QStringLiteral("presetsTC"));
    s.beginWriteArray(QStringLiteral("presetsTC"), int(ctPresets.size()));
    for (int i = 0; i < int(ctPresets.size()); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("nome"), ctPresets[i].name);
        s.setValue(QStringLiteral("largura"), ctPresets[i].width);
        s.setValue(QStringLiteral("nivel"), ctPresets[i].center);
    }
    s.endArray();
    s.endGroup();
}
