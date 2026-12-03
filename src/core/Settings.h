#pragma once
#include <QString>
#include <vector>
#include "WindowPresets.h"

// Preferências do usuário, gravadas no registro do Windows (QSettings).
struct AppSettings {
    std::vector<WindowPreset> ctPresets = defaultCtPresets();
    int cacheMb = 2048;
    bool autoMammoProtocol = true;
    bool syncWindowDefault = true;   // propaga janela/nível entre séries da mesma modalidade
    bool syncZoomDefault = false;    // propaga zoom/posição
    bool smoothInterpolation = true;
    bool showOverlay = true;
    int magnifierSize = 260;         // px
    double magnifierFactor = 2.5;

    static AppSettings load();
    void save() const;
};

// Configuração em uso (carregada no início, atualizada pela tela de configurações).
AppSettings& appSettings();
