#pragma once
#include <QImage>
#include <QLineF>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <functional>
#include "Measurement.h"
#include "OverlayLayout.h"
#include "core/DicomModel.h"
#include "core/ImageLoader.h"

// Área de visualização 2D: uma série por viewport.
class Viewport : public QWidget {
    Q_OBJECT
public:
    // Textos dos cantos desenhados na última pintura (testes)
    const QVector<overlay::PlacedLine>& overlayLines() const { return m_lastOverlay; }
    QFont overlayFont() const;
    QString currentImageKey() const { return imageKey(); }   // chave das medidas da imagem mostrada
    explicit Viewport(QWidget* parent = nullptr);
    ~Viewport() override;

    void setSeries(const StudyPtr& study, const SeriesPtr& series, int index = -1);
    // Troca a série mantendo a apresentação da tela (giro, espelhamento, orientação automática, zoom, deslocamento,
    // janela e inversão): usado ao pivotar o plano, para a imagem não "pular" quando o plano passa de 45°
    void setSeriesKeepingDisplay(const StudyPtr& study, const SeriesPtr& series);
    void clear();
    // Mesma série com mais imagens (leitura em andamento): mantém a imagem atual, a janela e o zoom
    void updateSeries(const StudyPtr& study, const SeriesPtr& series);
    SeriesPtr series() const { return m_series; }
    StudyPtr study() const { return m_study; }
    ImagePtr currentImage() const { return m_image; }
    const ImageRef* currentRef() const;
    int index() const { return m_index; }
    int imageCount() const { return m_series ? int(m_series->images.size()) : 0; }

    void setIndex(int i);
    void reloadImage() { loadCurrent(); }   // a imagem mostrada foi refeita com a mesma chave
    // Como setIndex, mas sem travar a interface: se a imagem não estiver na memória, ela é lida em segundo plano e o
    // quadro mostra a anterior até chegar (usado pelos quadros que acompanham a rolagem sincronizada)
    void setIndexDeferred(int i);
    bool loadPending() const { return m_loadPending; }
    // Ferramentas dos botões direito e do meio (o esquerdo usa setTool)
    void setButtonTool(Qt::MouseButton button, Tool t);
    // Ferramenta do botão esquerdo com tecla apertada (Shift ou Ctrl + arrastar)
    void setModifierTool(Qt::KeyboardModifier modifier, Tool t);
    Tool modifierTool(Qt::KeyboardModifier modifier) const;
    Tool buttonTool(Qt::MouseButton button) const;
    void setTool(Tool t);
    // Cursor do mouse com a figura da ferramenta
    static QCursor toolCursor(Tool t);
    void refreshCursor();
    void finishPolygon();   // termina o polígono em andamento (Enter, duplo clique, outro botão)
    void setActive(bool a);
    bool isActive() const { return m_active; }
    void setPeers(const QList<Viewport*>& peers) { m_peers = peers; }
    void setShowReferenceLines(bool on) { m_showRefLines = on; update(); }
    bool showReferenceLines() const { return m_showRefLines; }
    // Linhas de referência desenhadas neste quadro (em pixels de tela): a posição do corte do quadro ativo
    QVector<QLineF> referenceLineSegments() const;

    // Estado para sincronismo
    double windowCenter() const { return m_wc; }
    bool windowAdjusted() const { return m_windowSet; }   // janela mudada pelo usuário (não a do arquivo)
    double windowWidth() const { return m_ww; }
    double zoom() const { return m_zoom; }
    QPointF pan() const { return m_pan * fitScale(); }   // pixels da tela
    // Zoom e posição independentes do tamanho do quadro (guardar e restaurar)
    struct ViewState {
        double zoom = 1;
        QPointF pan;
    };
    ViewState viewState() const { return {m_zoom, m_pan}; }
    void restoreViewState(const ViewState& s);
    // Mesmo zoom e mesmo ponto da imagem no centro que em outro quadro, sem deixar a imagem sair deste
    void followView(const Viewport& other, bool mirrored);
    // Tudo o que o quadro mostra, para trocar com um quadro de outra janela
    struct Content {
        StudyPtr study;
        SeriesPtr series;
        int index = 0;
        QString caption;
        ViewState view;
        double center = 0, width = 1;
        bool windowSet = false, invert = false, flipH = false, flipV = false, defFlipH = false, defFlipV = false, autoFlipH = false;
        int rotation = 0, autoRotation = 0, alignH = 0;
    };
    Content content() const;
    void setContent(const Content& c);
    // Troca de quadros: perto do canto superior esquerdo o cursor vira o de troca, e arrastar dali até outro quadro
    // troca os dois de lugar
    bool inSwapCorner(const QPoint& pos) const;
    bool isSwapping() const { return m_swapDrag; }
    bool isSwapTarget() const { return m_swapTarget; }
    int alignH() const { return m_alignH; }
    int rotation() const { return m_rotation; }
    bool flippedH() const { return m_flipH; }
    bool flippedV() const { return m_flipV; }
    bool autoOriented() const { return m_autoRotation != 0 || m_autoFlipH; }
    void setViewState(double zoom, const QPointF& pan);

    // Padrões do hanging protocol (restaurados com R)
    void setDisplayDefaults(bool flipH, bool flipV, int alignH);
    bool defaultFlipH() const { return m_defFlipH; }
    bool defaultFlipV() const { return m_defFlipV; }
    int defaultAlignH() const { return m_alignH; }
    void setCaption(const QString& caption) { m_caption = caption; update(); }
    // Aviso de rolagem sincronizada com diferença fixada à mão (abaixo da legenda)
    void setSyncNote(const QString& note) { if (note != m_syncNote) { m_syncNote = note; update(); } }
    QString syncNote() const { return m_syncNote; }
    bool isSoloScroll() const { return m_soloScroll; }   // Alt + roda: só este quadro anda
    QString seriesName() const;                          // descrição, ou "Série n" sem descrição
    QRect seriesNameRect() const { return m_seriesNameRect; }   // onde foi desenhado (vazio: não aparece)
    int indexNear(const Vec3& p) const;                  // corte mais próximo do ponto; -1 sem posição
    QString caption() const { return m_caption; }
    // Rótulo ATUAL / ANTERIOR n do exame do quadro (calculado pela janela entre os exames abertos)
    void setStudyRankProvider(std::function<QString(const StudyPtr&)> f) { m_rankProvider = std::move(f); }
    QString studyRank() const;
    // Texto que aparece no topo do quadro (legenda do protocolo com o rótulo numerado)
    QString displayCaption() const;

    // Ações de visualização
    void setWindow(double center, double width);
    void resetWindow();
    void toggleInvert();
    void resetView();
    void rotate(int degrees);
    void flipHorizontal();
    void flipVertical();
    void toggleCine();
    bool isPlaying() const { return m_cine.isActive(); }
    double cineFps() const { return m_fps; }
    void deleteMeasurementNear(const QPoint& screenPos);
    // Medida desta imagem sob o ponto (borda, alça, rótulo ou dentro da ROI): índice na lista, -1 se nenhuma
    int measurementAt(const QPoint& screenPos) const;
    // Ctrl+C / Ctrl+V: copia a medida selecionada (se estiver nesta imagem) e cola a copiada nesta imagem
    bool copySelectedMeasurement();
    // Imagem do quadro para colar ou exportar: resolução maior que a da tela, com medidas e textos, sem a borda do
    // quadro, o destaque da seleção nem a lupa
    QImage snapshot();
    bool pasteMeasurement();
    bool hasSelectedMeasurementHere() const;
    void deleteAllMeasurements();
    // Ponta de medida sob o cursor (para ajustar arrastando): índices na lista da imagem e do ponto
    bool handleAt(const QPoint& screenPos, int* measurement, int* point) const;

    // Posição 3D do plano atual (para sincronismo e linhas de referência)
    bool planeInfo(Vec3& origin, Vec3& normal) const;
    void scrollToPosition(const Vec3& p, bool deferred = false);   // deferred: veja setIndexDeferred
    // Desloca a imagem (pan) para que o ponto p (no plano atual) fique no centro do quadro
    bool centerOn(const Vec3& p);
    // Desloca a imagem para que o ponto do paciente p fique na posição screen do quadro (zoom mantido)
    bool placeAt(const Vec3& p, const QPointF& screen);
    // Posição no quadro do ponto p projetado no plano da imagem; distToPlane (opcional) = distância em mm ao plano
    bool screenOf(const Vec3& p, QPointF* screen, double* distToPlane = nullptr) const;
    // Cruz do MPR: ponto em coordenadas do paciente (marcado se estiver perto do plano exibido)
    void setCrosshair(const Vec3& p) { m_crosshair = p; m_hasCrosshair = true; update(); }
    void clearCrosshair() { m_hasCrosshair = false; m_refLines.clear(); update(); }
    bool crosshair(Vec3* p) const { if (m_hasCrosshair) *p = m_crosshair; return m_hasCrosshair; }
    // Linhas dos outros planos do MPR: direção (coordenadas do paciente) e cor, passando pela cruz
    struct RefLine {
        Vec3 dir;
        QColor color;
    };
    void setReferenceLines(const QVector<RefLine>& lines) { m_refLines = lines; update(); }
    bool worldAt(const QPoint& screenPos, Vec3& out) const;
    // Posição ao longo de uma normal (sincronismo entre exames diferentes)
    bool currentKey(const Vec3& normal, double& key) const;
    void scrollToKey(const Vec3& normal, double key, bool deferred = false);

    // Conversões de coordenadas
    QTransform imageToScreen() const;
    QPointF screenToImage(const QPointF& p) const;

    // Camada extra desenhada sobre todas as imagens (ex.: máscara da volumetria), em coordenadas de tela, e captura
    // do mouse por uma ferramenta modal (marcar ponto, pincel). O gancho do mouse recebe pressionar, mover (também
    // sem botão) e soltar; true = evento consumido. Valem para todos os viewports de todas as janelas.
    using PaintHook = std::function<void(QPainter& p, const Viewport& v)>;
    using MouseHook = std::function<bool(Viewport& v, QMouseEvent* e)>;
    static void setPaintHook(PaintHook hook);
    static void setMouseHook(MouseHook hook);
    // Pergunta o texto da anotação (testes trocam a caixa de diálogo); vazio descarta
    static std::function<QString(QWidget*, const QString&)> s_textPrompt;
    static void updateAll();
    static QList<Viewport*> all();

    // Interação programática (usada nos testes)
    void addMeasurement(const Measurement& m);

signals:
    void activated(Viewport* self);
    void imageChanged(Viewport* self);
    void cursorInfo(const QString& text);
    void maximizeRequested(Viewport* self);
    void seriesDropped(Viewport* self, const QString& seriesUid);
    void swapRequested(Viewport* self, Viewport* other);
    void windowChanged(Viewport* self);
    void viewChanged(Viewport* self);
    void crosshairMoved(Viewport* self, const Vec3& point);
    // Ctrl + arrastar com a cruz: girar os outros planos (radianos, de u para v da imagem)
    void planeRotated(Viewport* self, double angle);
    // Clique simples com o botão direito (sem arrastar): pedir a lista de séries para trocar neste quadro
    void seriesMenuRequested(Viewport* self, const QPoint& globalPos);
    // Contador de vértebras: clique num ponto (remove = Ctrl+clique, apagar o rótulo mais próximo)
    void vertebraClicked(Viewport* self, const Vec3& point, bool remove);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void leaveEvent(QEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;

private:
    void loadCurrent();
    void startDeferredLoad();
    void deferredLoaded(const SeriesInfo* s);
    void ensureRendered();
    double fitScale() const;
    double aspectY() const;
    void drawOverlay(QPainter& p);
    void drawCaption(QPainter& p);
    void drawSeriesName(QPainter& p);
    void drawSwap(QPainter& p);
    bool swapMouse(QMouseEvent* e);      // true = o evento é da troca de quadros
    void setSwapHover(bool on);
    void endSwap();
    static Viewport* viewportAt(const QPoint& globalPos);
    bool m_swapHover = false;            // mouse no canto: mostra o botão de troca
    bool m_swapPress = false, m_swapDrag = false;
    bool m_swapTarget = false;           // outro quadro está sendo arrastado sobre este
    QPointer<Viewport> m_swapOver;
    QPoint m_swapStart;
    QRect m_seriesNameRect;
    void drawOrientation(QPainter& p);
    void drawScaleBar(QPainter& p);
    void drawColorBar(QPainter& p);   // legenda dos mapas coloridos
    void drawMeasurement(QPainter& p, const Measurement& m, bool draft, bool passing = false);
    void drawReferenceLines(QPainter& p);
    void drawCorners(QPainter& p, const overlay::Corners& corners);
    QVector<overlay::PlacedLine> m_lastOverlay;
    void updateCursorInfo(const QPoint& pos);
    QString orientationLabel(const Vec3& v) const;
    bool patientDirections(Vec3& row, Vec3& col) const;
    QString imageKey() const;
    void finishDraft();
    void storeMeasurement(Measurement m);
    void drawMagnifier(QPainter& p);
    void drawCrosshair(QPainter& p);
    void drawVertebrae(QPainter& p);

    StudyPtr m_study;
    Vec3 m_crosshair;
    bool m_hasCrosshair = false;
    QVector<RefLine> m_refLines;
    bool m_rotating = false;
    double m_rotAngle = 0;
    bool crosshairAngle(const QPoint& screenPos, double* angle) const;
public:
    // MPR oblíquo em 3 planos: ponto sobre uma linha de referência, longe do centro da cruz (arrastar gira os planos)
    bool overReferenceLine(const QPoint& screenPos) const;
    // Alças de rotação desenhadas nas linhas (posições em pixels de tela), para os testes e o cursor
    QVector<QPointF> rotationHandles() const;
private:
    bool crosshairScreen(QPointF* center, QVector<QPointF>* dirs) const;
    SeriesPtr m_series;
    ImagePtr m_image;
    int m_index = 0;
    QString m_error;

    double m_wc = 0, m_ww = 1;
    bool m_windowSet = false; // janela ajustada pelo usuário: mantida ao rolar
    bool m_invert = false;
    double m_zoom = 1.0;
    QPointF m_pan;   // deslocamento em unidades de fitScale(): acompanha o tamanho do quadro
    void setPan(const QPointF& screenPixels);
    QSizeF unitSize() const;   // imagem na tela com escala 1 (com a rotação)
    int m_rotation = 0;
    bool m_flipH = false, m_flipV = false;
    bool m_defFlipH = false, m_defFlipV = false;
    int m_autoRotation = 0;          // orientação padrão automática (anterior para cima...)
    bool m_autoFlipH = false;
    int m_alignH = 0;
    QString m_caption;
    QString m_syncNote;
    bool m_soloScroll = false;
    std::function<QString(const StudyPtr&)> m_rankProvider;

    QImage m_rendered;
    bool m_dirty = true;
    // rótulos das medidas (retângulo na tela, pela seq) para arrastar o rótulo
    QHash<quint64, QRectF> m_labelRects;
    quint64 m_labelDrag = 0;          // seq da medida com o rótulo sendo arrastado (0 = nenhum)
    QPointF m_labelDragStart, m_labelOffsetStart;
    quint64 labelAt(const QPoint& pos) const;
    bool m_loadPending = false;    // índice mudou e a imagem ainda está sendo lida (setIndexDeferred)
    bool m_loadInFlight = false;

    Tool m_tool = Tool::WindowLevel;
    bool m_active = false;
    bool m_showRefLines = true;
    QList<Viewport*> m_peers;

    // Interação do mouse
    Qt::MouseButton m_dragButton = Qt::NoButton;
    QPoint m_lastPos, m_pressPos;
    qint64 m_pressTime = 0;   // ms, para reconhecer o clique simples do botão direito
    double m_scrollAccum = 0;
    Tool m_shiftTool = Tool::Zoom, m_ctrlTool = Tool::Pan;   // Shift / Ctrl + arrastar com o botão esquerdo
    Tool m_rightTool = Tool::Zoom, m_middleTool = Tool::Pan;   // ferramenta Rolar: pixels arrastados ainda sem trocar de imagem
    Tool m_dragTool = Tool::WindowLevel;
    bool m_hasDraft = false;
    Measurement m_draft;
    int m_draftFixed = 0;
    // Distância por cliques: o 1º ponto fica preso ao paciente enquanto se rola até o corte do 2º
    bool m_capturing = false;         // desenhando para snapshot()
    bool m_floating = false;
    bool m_pressWasActive = false;
    bool m_floatingHasWorld = false;
    Vec3 m_floatingWorld;
    QString m_floatingKey;            // imagem do 1º ponto
    bool floatingDraft() const { return m_floating && m_hasDraft; }
    void imageAboutToChange();        // rolagem: mantém a distância por cliques, descarta os outros desenhos
    void updateFloatingDraft();       // projeta o 1º ponto na imagem atual
    void finishFloatingDraft(const QPointF& imagePoint);
    QVector<Measurement> spatialHere() const;   // distâncias 3D que cruzam este corte (medidas em outro)
    int m_editIndex = -1, m_editPoint = -1;   // ajuste de medida pronta (arrastar uma ponta)
    bool m_overHandle = false;
    bool m_magnifying = false;
    QPoint m_magPos;

    QTimer m_cine;
    double m_fps = 15;
};
