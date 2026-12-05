#pragma once
#include <QDialog>
#include <QImage>
#include <functional>
#include "core/Report.h"

class QComboBox;
class QTextEdit;
class QLabel;

// Janela do laudo (Ctrl+Shift+E): modelo por tipo de exame com os campos preenchidos, macros "@chave", medidas,
// imagens-chave e resultado das calculadoras; exporta PDF e Word e guarda o rascunho de cada exame.
class ReportEditor : public QDialog {
    Q_OBJECT
public:
    explicit ReportEditor(QWidget* parent = nullptr);

    // Exame atual (troca o rascunho mostrado). studyUid vazio: sem exame.
    void setStudy(const QString& studyUid, const report::Context& ctx);
    // Fontes de conteúdo, chamadas na hora de inserir
    void setMeasurementsProvider(std::function<QString()> f) { m_measurements = std::move(f); }
    void setKeyImagesProvider(std::function<QVector<QPair<QString, QImage>>()> f) { m_keyImages = std::move(f); }

    void applyTemplate(int index, bool ask = true);
    void insertText(const QString& text);          // no cursor (resultado de calculadora, medidas...)
    void insertMeasurements();
    void insertKeyImages();
    bool exportPdf(const QString& path);
    bool exportDocx(const QString& path);
    QStringList headerLines() const;
    QString footerText() const;

    QTextEdit* editor() const { return m_edit; }
    QComboBox* templateBox() const { return m_templates; }
    void saveDraft();

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    void reloadTemplates();
    void editTemplates();
    void editMacros();
    bool expandMacroAtCursor();
    void exportWithDialog(bool pdf);

    QComboBox* m_templates = nullptr;
    QTextEdit* m_edit = nullptr;
    QLabel* m_status = nullptr;
    QVector<report::Template> m_list;
    QVector<report::Macro> m_macros;
    QString m_studyUid;
    report::Context m_ctx;
    std::function<QString()> m_measurements;
    std::function<QVector<QPair<QString, QImage>>()> m_keyImages;
    int m_imageSeq = 0;
};
