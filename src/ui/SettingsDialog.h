#pragma once
#include <QDialog>
#include "core/Settings.h"

class QCheckBox;
class QDoubleSpinBox;
class QSpinBox;
class QTableWidget;

// Tela de configurações: presets de janela, desempenho e comportamento.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const AppSettings& current, QWidget* parent = nullptr);
    AppSettings result() const;

private:
    void fillPresets(const std::vector<WindowPreset>& presets);

    QTableWidget* m_presets;
    QSpinBox* m_cache;
    QCheckBox* m_autoMammo;
    QCheckBox* m_syncWindow;
    QCheckBox* m_syncZoom;
    QCheckBox* m_smooth;
    QCheckBox* m_overlay;
    QSpinBox* m_magSize;
    QDoubleSpinBox* m_magFactor;
};
