#pragma once
#include <QDialog>
#include "core/Settings.h"

class QCheckBox;
class QLineEdit;
class QDoubleSpinBox;
class QSpinBox;
class QTableWidget;

// Tela de configurações: presets de janela, visualização, banco de exames, rede DICOM e desempenho.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(const AppSettings& current, QWidget* parent = nullptr);
    AppSettings result() const;

private:
    void fillPresets(const std::vector<WindowPreset>& presets);
    void addNodeRow(const DicomNode& node);
    std::vector<DicomNode> nodes() const;

    AppSettings m_base;
    QTableWidget* m_presets;
    QSpinBox* m_cache;
    QCheckBox* m_autoMammo;
    QCheckBox* m_autoOrient;
    QCheckBox* m_mprWindow;
    QCheckBox* m_autoUpdate;
    QSpinBox* m_cleanupDays;
    QCheckBox* m_syncWindow;
    QCheckBox* m_syncZoom;
    QCheckBox* m_smooth;
    QCheckBox* m_gpu;
    QCheckBox* m_overlay;
    QSpinBox* m_magSize;
    QDoubleSpinBox* m_magFactor;
    QLineEdit* m_library;
    QCheckBox* m_importCopy;
    QLineEdit* m_ae;
    QSpinBox* m_port;
    QCheckBox* m_autoServer;
    QCheckBox* m_autoPrior;
    QTableWidget* m_nodes;
};
