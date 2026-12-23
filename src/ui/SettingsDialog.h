#pragma once
#include <QDialog>
#include "core/ImageLoader.h"
#include "core/Settings.h"

class QCheckBox;
class QComboBox;
class QTabWidget;
class QLineEdit;
class QDoubleSpinBox;
class QSpinBox;
class QTableWidget;

// Tela de configurações: presets de janela, visualização, banco de exames, rede DICOM e desempenho.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    // image: imagem do quadro ativo, para mostrar os valores das TAGS e oferecer as que existem no exame
    explicit SettingsDialog(const AppSettings& current, QWidget* parent = nullptr, const ImagePtr& image = nullptr);
    AppSettings result() const;

private:
    void fillPresets(const std::vector<WindowPreset>& presets);
    void buildOverlayPage(QTabWidget* tabs);
    void addTagRow(const overlaytags::OverlayTag& t, int row = -1);
    overlaytags::OverlayTag tagAt(int row) const;
    void addChosenTag();
    void moveTag(int delta);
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
    ImagePtr m_image;
    QTableWidget* m_tags;
    QComboBox* m_tagChoice;
    std::vector<QCheckBox*> m_builtins;
};
