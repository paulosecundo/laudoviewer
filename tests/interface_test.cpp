// Testes da interface: ícones da barra, ferramenta Rolar e atalhos personalizáveis.
#include "core/SeriesSearch.h"
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QDockWidget>
#include <QKeySequenceEdit>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QtTest>
#include <QJsonObject>
#include <QJsonArray>
#include <dcmtk/dcmdata/dctk.h>
#include <QLineEdit>
#include <QDirIterator>

#include "TestDicom.h"
#include "core/Settings.h"
#include "ui/Icons.h"
#include "ui/LayoutPicker.h"
#include <QDir>
#include <QDockWidget>
#include "ui/KeyImages.h"
#include "ui/WelcomePage.h"
#include "core/RecentStudies.h"
#include <QPushButton>
#include <QLabel>
#include "ui/MainWindow.h"
#include <QClipboard>
#include "ui/ShortcutDialog.h"
#include "ui/ToolbarDialog.h"
#include "ui/Viewport.h"
#include "ui/OverlayLayout.h"
#include "core/DisplayOrientation.h"
#include "core/StudyLayout.h"
#include "core/MeasureMatch.h"
#include <QImageReader>
#include "ui/MeasurementPanel.h"
#include "core/Session.h"
#include "core/DicomIndexer.h"
#include "core/StudyDatabase.h"
#include "ui/RoiDialog.h"
#include "ui/RecistDialog.h"
#include "core/Recist.h"
#include "ui/CalculatorDialog.h"
#include "ui/ReportEditor.h"
#include <QTextEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QPlainTextEdit>
#include "ui/SeriesBrowser.h"
#include "ui/Measurement.h"
#include "core/Mpr.h"
#include <QMenu>
#include <QTreeWidget>
#include <QScrollBar>
#include <QWheelEvent>

class InterfaceTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    // Abre a série de 40 cortes e devolve o viewport ativo
    Viewport* open(MainWindow& w)
    {
        w.resize(1000, 700);
        w.show();
        if (!QTest::qWaitForWindowExposed(&w))
            return nullptr;
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        if (!loaded.wait(20000))
            return nullptr;
        Viewport* v = w.activeViewport();
        return QTest::qWaitFor([v]() { return v->currentImage() != nullptr; }, 5000) ? v : nullptr;
    }

private slots:
    // cada teste começa sem a distribuição de quadros gravada por outro
    void init()
    {
        QFile::remove(studylayout::storagePath());
        QSettings().remove(QStringLiteral("ultimoLayout"));
        QFile::remove(mmatch::storagePath());
    }

    // vídeo do quadro ativo: todas as imagens como estão na tela, ida e volta, e a imagem atual preservada
    void seriesVideo()
    {
        QTemporaryDir dir;
        for (int i = 0; i < 8; ++i) {
            TestImage t;
            t.studyUid = "1.2.826.0.1.99.71";
            t.seriesUid = "1.2.826.0.1.99.71.1";
            t.rows = t.cols = 32;
            t.instanceNumber = i + 1;
            t.pixel = [i](int, int) { return Uint16(1000 + i * 100); };
            QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1.dcm").arg(i)), t));
        }
        MainWindow w;
        w.resize(800, 600);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_COMPARE(v->imageCount(), 8);
        v->setIndex(3);
        const QString gif = dir.filePath(QStringLiteral("cine.gif"));
        QString err;
        QVERIFY2(w.exportSeriesVideo(gif, video::Format::Gif, 8, 0, 7, true, &err), qPrintable(err));
        QCOMPARE(v->index(), 3);
        QImageReader r(gif);
        QCOMPARE(r.imageCount(), 8 + 6);   // 0..7 e volta 6..1
        QCOMPARE(r.read().width(), v->width());   // como na tela
        QVERIFY(w.exportSeriesVideo(dir.filePath(QStringLiteral("trecho.avi")), video::Format::Avi, 5, 5, 2, false, &err));
        QFile avi(dir.filePath(QStringLiteral("trecho.avi")));
        QVERIFY(avi.open(QIODevice::ReadOnly));
        QCOMPARE(avi.readAll().count("00dc"), 4 + 4);   // 4 quadros (2..5) + 4 entradas no índice
        QVERIFY(!w.exportSeriesVideo(QStringLiteral("/pasta/que/nao/existe/x.gif"), video::Format::Gif, 5, 0, 1, false, &err));
        QVERIFY(!err.isEmpty());
        QVERIFY(w.findChild<QAction*>(QStringLiteral("exportar_video")));
    }

    // medida no controle ligada à do exame anterior pelo nome, com o valor anterior e a variação
    void measurementNamesAcrossExams()
    {
        QTemporaryDir curDir, priorDir;
        auto write = [](const QTemporaryDir& d, const QByteArray& study, const QByteArray& date) {
            for (int i = 0; i < 10; ++i) {
                TestImage t;
                t.studyUid = study;
                t.seriesUid = study + ".1";
                t.studyDate = date;
                t.patientId = "MM1";
                t.description = "TORAX";
                t.rows = t.cols = 64;
                t.pixelSpacing = "1\\1";
                t.instanceNumber = i + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = QByteArray("0\\0\\") + QByteArray::number(5.0 * i);
                t.pixel = [](int x, int y) { return Uint16((x + y) % 50 + 1000); };
                if (!writeTestImage(d.filePath(QStringLiteral("%1.dcm").arg(i)), t))
                    return false;
            }
            return true;
        };
        QVERIFY(write(priorDir, "1.2.826.0.1.99.61", "20260601"));
        QVERIFY(write(curDir, "1.2.826.0.1.99.62", "20261201"));
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({priorDir.path(), curDir.path()});
        QVERIFY(loaded.wait(20000));
        QCOMPARE(int(w.studies().size()), 2);
        StudyPtr prior, cur;
        for (const StudyPtr& st : w.studies())
            (st->studyDate == QStringLiteral("20260601") ? prior : cur) = st;
        QVERIFY(prior && cur);
        Viewport* v = w.activeViewport();
        auto lastSeq = []() { return MeasurementStore::all().last().seq; };

        // anterior: 10 mm no corte 5
        v->setSeries(prior, prior->series[0], 5);
        QTRY_VERIFY(v->currentImage());
        v->addMeasurement(Measurement(Tool::Length, {QPointF(20, 20), QPointF(30, 20)}));
        QCoreApplication::processEvents();
        const quint64 priorSeq = lastSeq();
        QVERIFY(MeasurementStore::bySeq(priorSeq)->name.isEmpty());   // sem anterior gravado: sem nome
        // atual: 15 mm no mesmo lugar (corte vizinho) → ligada à do anterior, que ganha o nome "Lesão 1"
        v->setSeries(cur, cur->series[0], 6);
        QTRY_VERIFY(v->currentImage());
        v->addMeasurement(Measurement(Tool::Length, {QPointF(18, 21), QPointF(33, 21)}));
        const quint64 curSeq = lastSeq();
        QTRY_COMPARE(MeasurementStore::bySeq(curSeq)->name, QStringLiteral("Lesão 1"));
        const QString pt = MeasurementStore::bySeq(curSeq)->priorText;
        QVERIFY2(pt == QStringLiteral("anterior 10,0 mm em 01/06/2026; +50,0%"), qPrintable(pt));
        QCOMPARE(MeasurementStore::bySeq(priorSeq)->name, QStringLiteral("Lesão 1"));
        QCOMPARE(mmatch::load(prior->studyUid).records.value(0).name, QStringLiteral("Lesão 1"));

        // longe de qualquer medida do anterior: sem nome; sugestões não repetem "Lesão 1" deste exame
        v->addMeasurement(Measurement(Tool::Length, {QPointF(50, 50), QPointF(55, 50)}));
        const quint64 farSeq = lastSeq();
        QCoreApplication::processEvents();
        QVERIFY(MeasurementStore::bySeq(farSeq)->name.isEmpty());
        const QStringList sug = w.nameSuggestions(*MeasurementStore::bySeq(farSeq));
        QCOMPARE(sug, QStringList{QStringLiteral("Lesão 2")});
        // nome dado pelo painel (caixa trocada no teste)
        MeasurementPanel* panel = w.measurementPanel();
        MeasurementPanel::s_namePrompt = [](QWidget*, const QStringList& s, const QString&) { return s.value(0); };
        QVERIFY(panel->promptName(2));
        QCOMPARE(MeasurementStore::bySeq(farSeq)->name, QStringLiteral("Lesão 2"));
        QVERIFY(MeasurementStore::bySeq(farSeq)->priorText.isEmpty());
        // trocar o nome à mão para o do anterior traz o valor anterior
        QVERIFY(w.nameMeasurement(farSeq, QStringLiteral("lesão 1")));
        QVERIFY(MeasurementStore::bySeq(farSeq)->priorText.startsWith(QStringLiteral("anterior 10,0 mm")));
        QVERIFY(w.nameMeasurement(farSeq, QString()));
        panel->selectAll();
        const QString report = panel->reportText();
        QVERIFY2(report.contains(QStringLiteral("Lesão 1 — S")) &&
                     report.contains(QStringLiteral("(anterior 10,0 mm em 01/06/2026; +50,0%)")),
                 qPrintable(report));
        // gravado por exame ao fechar: no próximo controle, o atual vira o anterior
        QVERIFY(w.closeStudy(cur->studyUid));
        const auto saved = mmatch::load(cur->studyUid);
        QCOMPARE(saved.records.size(), 2);
        QCOMPARE(saved.records[0].name, QStringLiteral("Lesão 1"));
        QCOMPARE(saved.patientKey, QStringLiteral("id:MM1"));
        MeasurementStore::clearAll();
    }

    void calculatorsDialog()
    {
        MainWindow w;
        w.show();
        auto* act = w.findChild<QAction*>(QStringLiteral("calculadoras"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+K")));
        // uma medida bidimensional recente: Fleischner usa a média dos eixos
        Measurement m(Tool::Bidimensional, {QPointF(0, 0), QPointF(10, 0), QPointF(5, -3), QPointF(5, 3)});
        m.diametersMm = {9.0, 7.0};
        MeasurementStore::add(QStringLiteral("calc#0"), m);
        act->trigger();
        CalculatorDialog* d = w.calculators();
        QVERIFY(d && d->isVisible());
        QCOMPARE(d->tabs()->count(), 9);
        QCOMPARE(d->tabs()->tabText(0), QStringLiteral("Fleischner"));
        auto* use = d->findChild<QPushButton*>(QStringLiteral("usarMedida"));
        QVERIFY(use && use->isEnabled());
        use->click();
        QCOMPARE(d->findChild<QDoubleSpinBox*>(QStringLiteral("fleischnerTamanho"))->value(), 8.0);
        QVERIFY(d->currentResult().category.contains(QStringLiteral("6 a 8 mm")));
        QVERIFY(d->findChild<QPlainTextEdit*>(QStringLiteral("textoLaudo"))->toPlainText().contains(QStringLiteral("8,0 mm")));
        // TI-RADS usa o maior eixo
        d->showCalculator(QStringLiteral("TI-RADS"));
        use->click();
        QCOMPARE(d->findChild<QDoubleSpinBox*>(QStringLiteral("tiradsTamanho"))->value(), 9.0);
        QVERIFY(d->currentResult().category.startsWith(QStringLiteral("ACR TI-RADS TR4")));
        d->findChild<QCheckBox*>(QStringLiteral("tiradsPuntiformes"))->setChecked(true);
        QVERIFY(d->currentResult().category.startsWith(QStringLiteral("ACR TI-RADS TR5")));
        // O-RADS em cm
        d->showCalculator(QStringLiteral("O-RADS"));
        use->click();
        QCOMPARE(d->findChild<QDoubleSpinBox*>(QStringLiteral("oradsTamanho"))->value(), 0.9);
        // copiar
        d->showCalculator(QStringLiteral("Lung-RADS"));
        d->findChild<QDoubleSpinBox*>(QStringLiteral("lungTamanho"))->setValue(9.5);
        QCOMPARE(d->findChild<QLabel*>(QStringLiteral("categoriaCalculada"))->text(), QStringLiteral("Lung-RADS 4A"));
        d->findChild<QPushButton*>(QStringLiteral("copiarCalculo"))->click();
        QVERIFY(QApplication::clipboard()->text().startsWith(QStringLiteral("Lung-RADS 4A")));
        if (!qEnvironmentVariableIsEmpty("LV_CAPTURA"))   // captura para conferência visual
            d->grab().save(qEnvironmentVariable("LV_CAPTURA"));
        MeasurementStore::clearAll();
    }

    void overlayNoOverlap()
    {
        overlay::Corners c;
        c.topLeft = {QStringLiteral("PACIENTE COM UM NOME BEM COMPRIDO DA SILVA"), QStringLiteral("ID: 123456789"),
                     QStringLiteral("01/01/1950  76 anos  M"), QStringLiteral("04/12/2026 10:22:31"),
                     QStringLiteral("TC DE TÓRAX E ABDOME COM CONTRASTE")};
        c.topRight = {QStringLiteral("Série 3: Coronal MIP 15 mm reconstruída"), QStringLiteral("CT"),
                      QStringLiteral("Imagem 120 / 466"), QStringLiteral("Espessura: 15,00 mm"),
                      QStringLiteral("HOSPITAL E CLÍNICA DE IMAGEM DIAGNÓSTICA")};
        c.bottomLeft = {QStringLiteral("WL: 40  WW: 400"), QStringLiteral("Zoom: 87%"), QStringLiteral("512 × 512")};
        c.bottomRight = {QStringLiteral("Espaçamento: 0,7 mm"), QStringLiteral("Rotação: 90°")};
        const QFontMetrics fm(QFont(QStringLiteral("DejaVu Sans"), 9));
        if (fm.height() <= 0 || fm.horizontalAdvance(QStringLiteral("MMMM")) <= 0)
            QSKIP("sem fontes nesta plataforma (offscreen)");
        for (const QSize sz : {QSize(1200, 900), QSize(420, 380), QSize(260, 240), QSize(180, 120), QSize(120, 60)}) {
            const auto lines = overlay::layout(c, sz, fm);
            const QRect area(QPoint(0, 0), sz);
            for (int i = 0; i < lines.size(); ++i) {
                QVERIFY2(area.contains(lines[i].box), qPrintable(lines[i].text));
                for (int j = i + 1; j < lines.size(); ++j)
                    QVERIFY2(!lines[i].box.intersects(lines[j].box),
                             qPrintable(QStringLiteral("%1x%2: \"%3\" × \"%4\"").arg(sz.width()).arg(sz.height())
                                            .arg(lines[i].text, lines[j].text)));
            }
            if (sz.width() >= 1200) {
                QCOMPARE(lines.size(), 15);   // tudo aparece, sem abreviar
                for (const auto& l : lines)
                    QVERIFY(!l.text.endsWith(QStringLiteral("…")));
            }
            if (sz == QSize(260, 240)) {   // estreito: abrevia se precisar, mas mostra o nome e a série
                QStringList shown;
                for (const auto& l : lines)
                    shown << l.text;
                auto showsStartOf = [&](const QString& full) {
                    return std::any_of(lines.begin(), lines.end(), [&](const overlay::PlacedLine& l) {
                        QString t = l.text;
                        if (t.endsWith(QStringLiteral("…")))
                            t.chop(1);
                        return !t.isEmpty() && full.startsWith(t);
                    });
                };
                QVERIFY2(showsStartOf(c.topLeft.first()), qPrintable(shown.join(QStringLiteral(" | "))));
                QVERIFY2(showsStartOf(c.topRight.first()), qPrintable(shown.join(QStringLiteral(" | "))));
            }
        }
        // linhas vazias não ocupam lugar: o bloco de baixo encosta na borda
        overlay::Corners d;
        d.bottomLeft = {QStringLiteral("WL: 40  WW: 400"), QString()};
        const auto one = overlay::layout(d, QSize(400, 300), fm);
        QCOMPARE(one.size(), 1);
        QCOMPARE(one[0].box.bottom(), 300 - 6 - 1);
    }

    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName(QStringLiteral("LaudoViewerTeste"));
        QCoreApplication::setApplicationName(QStringLiteral("interface_test"));
        QSettings().clear();
        dicomutil::registerCodecs();
        for (int i = 0; i < 40; ++i) {
            TestImage t;
            t.instanceNumber = i + 1;
            t.orientation = "1\\0\\0\\0\\1\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(-2.0 * i);
            t.description = "AXIAL";
            t.frameOfRef = "1.2.826.0.1.99.76.9";
            t.pixel = [i](int x, int y) { return Uint16(100 + (x + y + i) % 50); };
            QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("%1.dcm").arg(i)), t));
        }
        // Exame com 5 séries de 3 imagens (preenchimento dos quadros novos)
        QDir().mkpath(m_dir.filePath(QStringLiteral("multi")));
        for (int s = 0; s < 5; ++s)
            for (int i = 0; i < 3; ++i) {
                TestImage t;
                t.studyUid = "1.2.826.0.1.99.77";
                t.seriesUid = QByteArray("1.2.826.0.1.99.77.") + QByteArray::number(s + 1);
                t.seriesNumber = s + 1;
                t.instanceNumber = i + 1;
                t.description = QByteArray("SERIE ") + QByteArray::number(s + 1);
                QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("multi/%1_%2.dcm").arg(s).arg(i)), t));
            }
    }

    void layoutPicker()
    {
        MainWindow w;
        w.resize(1200, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("multi"))});
        QVERIFY(loaded.wait(20000));
        QTRY_VERIFY(w.activeViewport()->currentImage());

        LayoutPicker* p = w.layoutPicker();
        QVERIFY(p);
        p->resize(p->sizeHint());
        p->setCurrent(w.layoutRows(), w.layoutCols());
        // Passar o mouse sobre a célula (linha 3, coluna 4) destaca 3 × 4
        auto move = [p](const QPoint& pos) {   // o seletor fica num menu fechado: evento direto
            QMouseEvent ev(QEvent::MouseMove, pos, p->mapToGlobal(pos), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(p, &ev);
        };
        move(p->cellRect(2, 3).center());
        QCOMPARE(p->hoverRows(), 3);
        QCOMPARE(p->hoverCols(), 4);
        // Clicar na célula (2, 2) escolhe 2 × 2 e preenche os quadros novos com as outras séries
        QSignalSpy picked(p, &LayoutPicker::picked);
        {
            const QPoint pos = p->cellRect(1, 1).center();
            QMouseEvent ev(QEvent::MouseButtonRelease, pos, p->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(p, &ev);
        }
        QCOMPARE(picked.count(), 1);
        QCOMPARE(w.layoutRows(), 2);
        QCOMPARE(w.layoutCols(), 2);
        const auto vps = w.visibleViewports();
        QCOMPARE(int(vps.size()), 4);
        QSet<QString> uids;
        for (Viewport* v : vps) {
            QVERIFY(v->series());
            uids.insert(v->series()->seriesUid);
        }
        QCOMPARE(int(uids.size()), 4);   // 4 séries diferentes
        // Layout grande: as 5 séries aparecem e o resto fica vazio
        w.chooseLayout(6, 8);
        QCOMPARE(int(w.visibleViewports().size()), 48);
        int filled = 0;
        for (Viewport* v : w.visibleViewports())
            filled += v->series() != nullptr;
        QCOMPARE(filled, 5);
        // Limite
        w.setLayoutGrid(20, 20);
        QCOMPARE(w.layoutRows(), 6);
        QCOMPARE(w.layoutCols(), 8);
        w.chooseLayout(1, 1);
        QCOMPARE(int(w.visibleViewports().size()), 1);
        if (!qEnvironmentVariableIsEmpty("LAUDO_SHOT_LAYOUT")) {
            p->setCurrent(2, 3);
            move(p->cellRect(3, 4).center());
            p->grab().save(qEnvironmentVariable("LAUDO_SHOT_LAYOUT"));
        }
    }

    void seriesListLabels()
    {
        MainWindow w;
        QVERIFY(open(w));
        QTreeWidget* tree = w.seriesBrowser();
        QTreeWidgetItem* study = tree->topLevelItem(0);
        QVERIFY(study && study->childCount() == 1);
        QCOMPARE(study->child(0)->text(0), QStringLiteral("AXIAL"));   // só a descrição da série
        QVERIFY(study->child(0)->toolTip(0).contains(QStringLiteral("40 imagem")));
    }

    void hidePatientData()
    {
        MainWindow w;
        QVERIFY(open(w));
        QTreeWidget* tree = w.seriesBrowser();
        QVERIFY(tree->topLevelItem(0)->text(0).contains(QStringLiteral("TESTE")));
        QVERIFY(w.windowTitle().contains(QStringLiteral("TESTE")));
        QAction* hide = w.commandAction(QStringLiteral("ocultar_paciente"));
        QVERIFY(hide && hide->isCheckable());
        QCOMPARE(hide->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+H")));
        hide->trigger();
        QVERIFY(appSettings().hidePatientData);
        QVERIFY(!tree->topLevelItem(0)->text(0).contains(QStringLiteral("TESTE")));
        QVERIFY(tree->topLevelItem(0)->text(0).contains(QStringLiteral("oculto")));
        QCOMPARE(w.windowTitle(), QStringLiteral("Natila Dicom Viewer"));
        // A imagem copiada também sai sem o nome: o texto do canto muda
        const QImage shown = w.activeViewport()->grab().toImage();
        hide->trigger();
        QVERIFY(!appSettings().hidePatientData);
        QVERIFY(w.windowTitle().contains(QStringLiteral("TESTE")));
        QVERIFY(w.activeViewport()->grab().toImage() != shown);
    }

    void mouseButtonTools()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QCOMPARE(w.buttonTool(Qt::RightButton), Tool::Zoom);
        QCOMPARE(w.buttonTool(Qt::MiddleButton), Tool::Pan);
        // Botão direito com a distância, esquerdo com a janela
        w.setButtonTool(Qt::RightButton, Tool::Length);
        QCOMPARE(v->buttonTool(Qt::RightButton), Tool::Length);
        const QString key = v->currentRef()->key();
        const int before = int(MeasurementStore::forImage(key).size());
        const QPoint c = v->rect().center();
        QTest::mousePress(v, Qt::RightButton, Qt::NoModifier, c);
        QTest::mouseMove(v, c + QPoint(40, 0));
        QTest::mouseMove(v, c + QPoint(80, 0));
        QTest::mouseRelease(v, Qt::RightButton, Qt::NoModifier, c + QPoint(80, 0));
        QCOMPARE(int(MeasurementStore::forImage(key).size()), before + 1);
        QCOMPARE(MeasurementStore::forImage(key).back().type, Tool::Length);
        // Botão do meio com rolar
        w.setButtonTool(Qt::MiddleButton, Tool::Scroll);
        const int idx = v->index();
        QTest::mousePress(v, Qt::MiddleButton, Qt::NoModifier, c);
        for (int dy = 10; dy <= 80; dy += 10)
            QTest::mouseMove(v, c + QPoint(0, dy));
        QTest::mouseRelease(v, Qt::MiddleButton, Qt::NoModifier, c + QPoint(0, 80));
        QVERIFY(v->index() > idx);
        // Gravado nas configurações; clique direito no ícone da barra escolhe o botão direito
        QCOMPARE(AppSettings::load().rightButtonTool, int(Tool::Length));
        QAction* zoomAct = w.commandAction(QStringLiteral("ferramenta_zoom"));
        QVERIFY(w.toolbarFor(zoomAct));
        QWidget* zoomBtn = w.toolbarFor(zoomAct)->widgetForAction(zoomAct);
        QVERIFY(zoomBtn);
        QTest::mousePress(zoomBtn, Qt::RightButton);
        QCOMPARE(w.buttonTool(Qt::RightButton), Tool::Zoom);
        QCOMPARE(w.buttonTool(Qt::LeftButton), Tool::WindowLevel);   // o esquerdo não mudou
        w.setButtonTool(Qt::MiddleButton, Tool::Pan);
    }

    void reconButton()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QVERIFY(w.reconMenu());
        QSignalSpy ready(&w, &MainWindow::mprReady);
        const QString source = v->series()->seriesUid;
        w.setReconMode(int(mpr::Mode::Mip));
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() >= 1, 20000);
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        QCOMPARE(spec.thickness, 10.0);
        w.setReconThickness(5);
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 5.0);
        QCOMPARE(spec.mode, mpr::Mode::Mip);
        w.setReconMode(int(mpr::Mode::MinIp));
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.mode, mpr::Mode::MinIp);
        QCOMPARE(spec.thickness, 5.0);
        w.setReconPlane(int(mpr::Plane::Coronal));
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.plane, mpr::Plane::Coronal);
        QCOMPARE(spec.thickness, 5.0);
        // O menu marca o estado atual
        emit w.reconMenu()->aboutToShow();
        QStringList checked;
        for (QAction* a : w.reconMenu()->actions())
            if (a->isChecked())
                checked << a->text();
        QCOMPARE(checked, QStringList({QStringLiteral("Coronal"), QStringLiteral("MinIP (mínima intensidade)"),
                                       QStringLiteral("5 mm")}));
        w.setReconMode(-1);
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 0.0);
        w.setReconPlane(int(mpr::Plane::Original));
        QCOMPARE(v->series()->seriesUid, source);   // volta aos cortes adquiridos
    }

    void reconToolbar()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QToolBar* bar = w.reconToolbar();
        QVERIFY(bar);
        // a reconstrução fica na aba própria da barra
        QVERIFY(w.showToolbarTab(QStringLiteral("Reconstrução")));
        QTRY_VERIFY(bar->isVisible());
        auto action = [&w](const char* id) { return w.findChild<QAction*>(QString::fromLatin1(id)); };
        QAction* axial = action("plano_axial");
        QAction* coronal = action("plano_coronal");
        QVERIFY(axial && coronal && action("plano_sagital") && action("plano_original"));
        QCOMPARE(coronal->shortcut(), QKeySequence(QStringLiteral("Shift+C")));
        QVERIFY(action("plano_original")->isChecked());
        QSignalSpy ready(&w, &MainWindow::mprReady);
        coronal->trigger();   // reconstrução coronal sem abrir o MPR
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() >= 1, 20000);
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.plane, mpr::Plane::Coronal);
        QTRY_VERIFY(coronal->isChecked());
        // espessura pela caixa da barra: as setas seguem os passos usuais
        auto* spin = w.findChild<SlabSpinBox*>(QStringLiteral("espessura"));
        QVERIFY(spin);
        QCOMPARE(spin->value(), 0.0);
        QCOMPARE(spin->text(), QStringLiteral("fino"));
        spin->stepBy(3);   // 1, 2, 3
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 3.0);
        spin->stepBy(1);
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 5.0);
        QCOMPARE(spec.plane, mpr::Plane::Coronal);
        QAction* minip = action("modo_recon_3");
        QVERIFY(minip);
        minip->trigger();
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.mode, mpr::Mode::MinIp);
        QCOMPARE(spec.thickness, 5.0);
        auto* slider = w.findChild<QSlider*>(QStringLiteral("espessuraSlider"));
        QVERIFY(slider);
        QCOMPARE(slider->value(), 5);
        slider->setValue(20);
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 20.0);
        QCOMPARE(spin->value(), 20.0);
        action("modo_recon_0")->trigger();   // fino
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.thickness, 0.0);
        QCOMPARE(spin->value(), 0.0);
        axial->trigger();
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QCOMPARE(spec.plane, mpr::Plane::Axial);
        // ocultar dados fica no início da primeira aba
        QToolBar* tb = w.toolbarPage(QStringLiteral("Início"));
        QVERIFY(tb);
        const QList<QAction*> acts = tb->actions();
        const int hide = acts.indexOf(action("ocultar_paciente"));
        QVERIFY(hide >= 0 && hide < 5);
    }

    void autoOrientation()
    {
        // RM de mamas gravada com linha = posterior e coluna = esquerda (cortes axiais "deitados")
        QTemporaryDir dir;
        for (int i = 0; i < 4; ++i) {
            TestImage t;
            t.studyUid = "1.2.826.0.1.99.88";
            t.seriesUid = "1.2.826.0.1.99.88.1";
            t.modality = "MR";
            t.instanceNumber = i + 1;
            t.orientation = "0\\1\\0\\1\\0\\0";
            t.position = QByteArray("0\\0\\") + QByteArray::number(-3.0 * i);
            t.description = "AX MAMAS";
            QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1.dcm").arg(i)), t));
        }
        for (bool enabled : {true, false}) {
            appSettings().autoOrient = enabled;
            MainWindow w;
            w.resize(1000, 700);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QSignalSpy loaded(&w, &MainWindow::loadFinished);
            w.loadPaths({dir.path()});
            QVERIFY(loaded.wait(20000));
            Viewport* v = w.activeViewport();
            QVERIFY(QTest::qWaitFor([v]() { return v->currentImage() != nullptr; }, 5000));
            QCOMPARE(v->autoOriented(), enabled);
            orient::Transform t;
            t.rotation = v->rotation();
            t.flipH = v->flippedH();
            t.flipV = v->flippedV();
            const Vec3 row(0, 1, 0), col(1, 0, 0);
            const Vec3 right = orient::screenToPatient(row, col, t, 1, 0), down = orient::screenToPatient(row, col, t, 0, 1);
            if (enabled) {
                QVERIFY(right.x > 0.99);   // direita da tela = esquerda do paciente
                QVERIFY(down.y > 0.99);    // baixo = posterior (anterior para cima)
                // "Restaurar visualização" volta para a orientação padrão, não para a gravada
                v->rotate(90);
                v->resetView();
                QCOMPARE(v->rotation(), t.rotation);
                QCOMPARE(v->flippedH(), t.flipH);
            } else {
                QVERIFY(t.isIdentity());
            }
        }
        appSettings().autoOrient = true;
        // série já na orientação padrão não muda
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QVERIFY(!v->autoOriented());
        QCOMPARE(v->rotation(), 0);
    }

    // Exame com muitas séries de mesma descrição, para a lista e para a distribuição gravada
    bool writeLongStudy(const QString& folder, const QByteArray& studyUid, const QByteArray& date, int series)
    {
        QDir().mkpath(folder);
        for (int k = 0; k < series; ++k)
            for (int i = 0; i < 12; ++i) {
                TestImage t;
                t.modality = "CT";
                t.patientId = "LONGO";
                t.patientName = "LONGO^TESTE";
                t.studyDate = date;
                t.studyUid = studyUid;
                t.seriesUid = studyUid + "." + QByteArray::number(k + 1);
                t.frameOfRef = studyUid + ".99";
                t.description = "Axial";
                t.instanceNumber = i + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = "0\\0\\" + QByteArray::number(100 - i * 3);
                t.pixelSpacing = "1\\1";
                t.pixel = [i, k](int x, int y) { return Uint16(x * 10 + y * 3 + i * 20 + k); };
                if (!writeTestImage(folder + QStringLiteral("/s%1_%2.dcm").arg(k, 2, 10, QLatin1Char('0')).arg(i, 2, 10, QLatin1Char('0')), t))
                    return false;
            }
        return true;
    }

    void seriesListScroll()
    {
        QTemporaryDir dir;
        QVERIFY(writeLongStudy(dir.path(), "1.2.826.0.1.99.71", "20261201", 14));
        MainWindow w;
        w.resize(1000, 700);
        w.setLayoutGrid(1, 2);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        SeriesBrowser* list = w.seriesBrowser();
        QTreeWidgetItem* study = list->topLevelItem(0);
        QCOMPARE(study->childCount(), 14);
        QScrollBar* bar = list->verticalScrollBar();
        QTRY_VERIFY(bar->isVisible() && bar->maximum() > 0);
        QTest::qWait(300);   // a barra de rolagem estreita o painel e as miniaturas
        const int itemHeight = list->visualItemRect(study->child(1)).height();
        QVERIFY(itemHeight > 60 && bar->maximum() > 5 * itemHeight);
        auto wheel = [&](int delta) {
            const QPointF c = list->viewport()->rect().center();
            QWheelEvent e(c, list->viewport()->mapToGlobal(c), QPoint(), QPoint(0, delta), Qt::NoButton, Qt::NoModifier,
                          Qt::NoScrollPhase, false);
            QApplication::sendEvent(list->viewport(), &e);
        };
        // um passo da roda anda menos que uma série (antes: três séries)
        wheel(-120);
        QTRY_COMPARE(bar->value(), list->wheelStep());
        QVERIFY2(bar->value() >= itemHeight / 4 && bar->value() <= itemHeight * 3 / 4, qPrintable(QString::number(bar->value())));
        // passos seguidos se somam, mesmo com a animação em andamento
        wheel(-120);
        wheel(-120);
        wheel(-120);
        QTRY_COMPARE(bar->value(), 4 * list->wheelStep());
        // rodas de alta resolução: 8 passos de 15 = um passo inteiro
        for (int i = 0; i < 8; ++i)
            wheel(15);
        QTRY_VERIFY(std::abs(bar->value() - 3 * list->wheelStep()) <= 1);

        // a lista refeita (série nova, reconstrução) continua no mesmo ponto
        QTest::qWait(200);
        const int before = bar->value();
        list->setStudies(w.studies());
        QCOMPARE(bar->value(), before);
        list->topLevelItem(0)->setExpanded(false);
        list->setStudies(w.studies());
        QVERIFY(!list->topLevelItem(0)->isExpanded());
        list->topLevelItem(0)->setExpanded(true);

        // séries que estão nos quadros: destacadas (2 = quadro ativo)
        auto mark = [&](int k) { return list->topLevelItem(0)->child(k)->data(0, Qt::UserRole + 3).toInt(); };
        w.visibleViewports()[1]->setSeries(w.studies().front(), w.studies().front()->series[5]);
        QTRY_COMPARE(mark(5), 1);
        QTRY_COMPARE(mark(0), 2);
        QCOMPARE(mark(3), 0);
        QTest::mouseClick(w.visibleViewports()[1], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
        QTRY_COMPARE(mark(5), 2);
        QTRY_COMPARE(mark(0), 1);
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_LISTA");
        if (!shot.isEmpty()) {
            QTest::qWait(600);
            w.grab().save(shot);
        }
    }

    // Barra de pesquisa da lista de estudos e séries
    void seriesSearch()
    {
        StudyInfo st;
        st.patientName = "SILVA^JOSÉ";
        st.studyDate = "20251203";
        st.studyDescription = "RM Coluna Lombar";
        SeriesInfo s;
        s.description = "T2_FSE Médula 5mm b1000";
        s.modality = "MR";
        s.seriesNumber = 12;
        s.hasOrientation = true;
        s.rowDir = Vec3(0, 1, 0);
        s.colDir = Vec3(0, 0, -1);
        auto hit = [&](const char* q, bool hide = false) { return seriessearch::matches(st, s, QString::fromUtf8(q), hide); };
        QVERIFY(hit("") && hit("t2") && hit("FSE t2") && hit("medula") && hit("MÉDULA") && hit("t2 sag") && hit("mr lombar"));
        QVERIFY(hit("jose silva") && !hit("jose", true) && hit("03/12/2025") && hit("2025"));
        QVERIFY(hit("12") && hit("5") && hit("1000") && !hit("3") && !hit("000"));
        QVERIFY(!hit("t1") && !hit("t2 axial") && !hit("coronal"));

        QTemporaryDir dir;
        const char* names[] = {"T1 Axial", "T2 Axial", "T2 FLAIR", "Difus\xE3o b1000", "T1 p\xF3s contraste", "SWI"};
        for (int k = 0; k < 12; ++k)
            for (int i = 0; i < 2; ++i) {
                TestImage t;
                t.modality = "MR";
                t.patientId = "PESQ";
                t.patientName = "PESQUISA^TESTE";
                t.studyDate = k < 6 ? "20261201" : "20250101";
                t.studyUid = k < 6 ? "1.2.826.0.1.99.76" : "1.2.826.0.1.99.77";
                t.seriesUid = QByteArray(t.studyUid) + "." + QByteArray::number(k + 1);
                t.frameOfRef = QByteArray(t.studyUid) + ".99";
                t.description = names[k % 6];
                t.instanceNumber = i + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                t.position = "0\\0\\" + QByteArray::number(i * 3);
                t.pixelSpacing = "1\\1";
                t.pixel = [k](int x, int y) { return Uint16(x * 10 + y * 3 + k * 40); };
                QVERIFY(writeTestImage(dir.path() + QStringLiteral("/p%1_%2.dcm").arg(k).arg(i), t));
            }
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        SeriesBrowser* list = w.seriesBrowser();
        auto* field = w.findChild<QLineEdit*>(QStringLiteral("pesquisaSeries"));
        auto* status = w.findChild<QLabel*>(QStringLiteral("resultadoPesquisa"));
        QVERIFY(field && status);
        QCOMPARE(list->topLevelItemCount(), 2);
        QVERIFY(!field->hasFocus() && !status->isVisible());
        auto shownSeries = [&]() {
            QStringList out;
            for (int i = 0; i < list->topLevelItemCount(); ++i)
                for (int k = 0; k < list->topLevelItem(i)->childCount(); ++k)
                    if (!list->topLevelItem(i)->isHidden() && !list->topLevelItem(i)->child(k)->isHidden())
                        out << list->topLevelItem(i)->child(k)->text(0);
            return out;
        };
        QCOMPARE(shownSeries().size(), 12);
        list->topLevelItem(1)->setExpanded(false);
        w.activateWindow();
        const int tool = int(w.buttonTool(Qt::LeftButton));
        w.findChild<QAction*>(QStringLiteral("pesquisar_series"))->trigger();
        QTRY_VERIFY(field->hasFocus());
        // letras e números digitados vão para o campo, não para os atalhos (D = distância, 2 = janela...)
        QTest::keyClicks(field, QStringLiteral("dif"));
        QCOMPARE(int(w.buttonTool(Qt::LeftButton)), tool);
        QCOMPARE(shownSeries(), QStringList({QStringLiteral("Difusão b1000"), QStringLiteral("Difusão b1000")}));
        QVERIFY(list->topLevelItem(1)->isExpanded());   // o exame recolhido abre para mostrar o resultado
        QCOMPARE(status->text(), QStringLiteral("2 de 12 séries"));
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_PESQ");
        if (!shot.isEmpty()) {
            QTest::qWait(500);
            w.grab().save(shot);
        }
        // a lista refeita durante a pesquisa continua filtrada
        list->setStudies(w.studies());
        QCOMPARE(shownSeries().size(), 2);
        // seta e Enter: abre a segunda no quadro ativo e devolve o teclado a ele
        QString uid;
        for (int k = 0; k < 6; ++k)
            if (list->topLevelItem(1)->child(k)->text(0).startsWith(QStringLiteral("Dif")))
                uid = list->topLevelItem(1)->child(k)->data(0, Qt::UserRole).toString();
        field->setText(QStringLiteral("difusao"));
        QTest::keyClick(field, Qt::Key_Down);
        QTest::keyClick(field, Qt::Key_Return);
        QTRY_COMPARE(w.activeViewport()->series()->seriesUid, uid);
        QTRY_VERIFY(!field->hasFocus());
        // um exame só, pela data; nada encontrado; Esc limpa e recolhe de novo o que estava recolhido
        field->setText(QStringLiteral("2025 t1"));
        QCOMPARE(shownSeries().size(), 2);
        QVERIFY(list->topLevelItem(0)->isHidden() != list->topLevelItem(1)->isHidden());
        field->setText(QStringLiteral("xyz"));
        QCOMPARE(shownSeries().size(), 0);
        QVERIFY(status->isVisible() && status->text().startsWith(QStringLiteral("Nenhuma")));
        field->setFocus();
        QTest::keyClick(field, Qt::Key_Return);   // sem resultado: não troca a série
        QCOMPARE(w.activeViewport()->series()->seriesUid, uid);
        QTest::keyClick(field, Qt::Key_Escape);
        QVERIFY(field->text().isEmpty() && !status->isVisible());
        QCOMPARE(shownSeries().size(), 12);
        QVERIFY(list->topLevelItem(0)->isExpanded() && !list->topLevelItem(1)->isExpanded());
    }

    // Fechar e reabrir: mesmas séries, imagens, reconstruções, quadros vazios e o anterior ao lado, com o exame lido em partes
    void restoreLayoutWhileLoading()
    {
        QTemporaryDir dir, oldDir;
        const QByteArray uid = "1.2.826.0.1.99.72", oldUid = "1.2.826.0.1.99.73";
        QVERIFY(writeLongStudy(dir.path(), uid, "20261201", 14));
        QVERIFY(writeLongStudy(oldDir.path(), oldUid, "20250101", 1));
        const bool autoProtocol = appSettings().autoViewProtocol;
        appSettings().autoViewProtocol = false;
        const QString s13 = QString::fromLatin1(uid + ".13"), s14 = QString::fromLatin1(uid + ".14"), s3 = QString::fromLatin1(uid + ".3");
        auto load = [](MainWindow& w, const QString& folder) {
            QSignalSpy loaded(&w, &MainWindow::loadFinished);
            w.loadPaths({folder});
            return loaded.wait(20000);
        };
        auto seriesOf = [](const StudyPtr& st, const QString& u) {
            for (const SeriesPtr& s : st->series)
                if (s->seriesUid == u)
                    return s;
            return SeriesPtr();
        };
        auto check = [&](MainWindow& w, bool priorOpen) {
            QCOMPARE(w.layoutRows(), 2);
            QCOMPARE(w.layoutCols(), 3);
            const auto v = w.visibleViewports();
            QVERIFY(v[0]->series() && v[1]->series() && v[3]->series() && v[4]->series());
            QCOMPARE(v[0]->series()->seriesUid, s14);   // última série lida, com a mesma descrição de todas
            QCOMPARE(v[0]->index(), 7);
            QVERIFY(!v[2]->series());                   // vazio continua vazio
            QCOMPARE(v[3]->series()->seriesUid, s3);
            QCOMPARE(v[3]->index(), 2);
            mpr::Spec spec;
            QTRY_VERIFY(mpr::parseSeries(v[1]->series(), &spec));   // coronal MIP 6 mm da série 13
            QCOMPARE(mpr::volume(spec.volumeId)->source->seriesUid, s13);
            QCOMPARE(int(spec.plane), int(mpr::Plane::Coronal));
            QCOMPARE(int(spec.mode), int(mpr::Mode::Mip));
            QCOMPARE(spec.thickness, 6.0);
            QCOMPARE(v[1]->index(), 11);
            QTRY_VERIFY(mpr::parseSeries(v[4]->series(), &spec));   // oblíquo da série 3 (outro volume)
            QCOMPARE(mpr::volume(spec.volumeId)->source->seriesUid, s3);
            QVERIFY(mpr::isOblique(spec.plane));
            Vec3 a, b, step;
            QVERIFY(mpr::planeAxes(spec.plane, &a, &b, &step));
            QVERIFY(a.dot(Vec3(std::cos(0.3), std::sin(0.3), 0)) > 0.9999);
            QVERIFY(step.z < -0.9999);
            QCOMPARE(v[4]->index(), 4);
            QCOMPARE(bool(v[5]->series()), priorOpen);
            if (priorOpen) {
                QCOMPARE(v[5]->study()->studyUid, QString::fromLatin1(oldUid));
                QCOMPARE(v[5]->index(), 9);
            }
            QCOMPARE(w.activeViewport(), v[3]);
        };
        {
            MainWindow w;
            w.resize(1200, 800);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QVERIFY(load(w, dir.path()));
            QVERIFY(load(w, oldDir.path()));
            QCOMPARE(int(w.studies().size()), 2);
            w.setSync(false);
            w.setLayoutGrid(2, 3);
            const StudyPtr st = w.studies()[0], old = w.studies()[1];
            const auto v = w.visibleViewports();
            v[0]->setSeries(st, seriesOf(st, s14), 7);
            v[3]->setSeries(st, seriesOf(st, s3), 2);
            v[2]->setSeries(nullptr, nullptr);
            v[5]->setSeries(old, old->series[0], 9);
            const int vol13 = mpr::registerVolume(mpr::buildVolume(seriesOf(st, s13)));
            v[1]->setSeries(st, mpr::makeSeries(vol13, mpr::Plane::Coronal, mpr::Mode::Mip, 6), 11);
            const int vol3 = mpr::registerVolume(mpr::buildVolume(seriesOf(st, s3)));
            const mpr::Plane ob = mpr::registerPlane(Vec3(std::cos(0.3), std::sin(0.3), 0), Vec3(-std::sin(0.3), std::cos(0.3), 0), true);
            v[4]->setSeries(st, mpr::makeSeries(vol3, ob, mpr::Mode::Average, 0), 4);
            QTest::mouseClick(v[3], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));
            check(w, true);
            if (QTest::currentTestFailed())
                return;
            w.closeAllStudies();
            QVERIFY(w.studies().empty());

            // reabre na mesma janela, com a leitura em partes
            w.setLayoutGrid(1, 1);
            MainWindow::setPartialInterval(0);
            QSignalSpy partial(&w, &MainWindow::partialLoaded);
            const bool ok = load(w, dir.path());
            MainWindow::setPartialInterval(400);
            QVERIFY(ok);
            QVERIFY(partial.count() >= 1);
            check(w, false);
            if (QTest::currentTestFailed())
                return;
            QVERIFY(load(w, oldDir.path()));   // o anterior aberto depois volta ao quadro dele
            check(w, true);
            if (QTest::currentTestFailed())
                return;
            w.close();
        }
        {   // outro início do programa
            MainWindow w;
            w.resize(1200, 800);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QVERIFY(load(w, dir.path()));
            check(w, false);
            if (QTest::currentTestFailed())
                return;
            // só reconstruções na tela também ficam gravadas
            w.setLayoutGrid(1, 1);
            const StudyPtr st = w.studies()[0];
            const int vol = mpr::registerVolume(mpr::buildVolume(seriesOf(st, s13)));
            w.visibleViewports()[0]->setSeries(st, mpr::makeSeries(vol, mpr::Plane::Sagittal, mpr::Mode::Average, 0), 5);
            QVERIFY(w.closeStudy());
            QVERIFY(load(w, dir.path()));
            QCOMPARE(w.visibleViewports().size(), 1);
            mpr::Spec spec;
            QTRY_VERIFY(mpr::parseSeries(w.visibleViewports()[0]->series(), &spec));
            QCOMPARE(int(spec.plane), int(mpr::Plane::Sagittal));
            QCOMPARE(w.visibleViewports()[0]->index(), 5);
            w.closeAllStudies();
        }
        appSettings().autoViewProtocol = autoProtocol;
        QSettings().remove(QStringLiteral("ultimoLayout"));
    }

    // Zoom, posição e duplo clique com sincronização: nenhum quadro pode perder a imagem
    void imagesStayVisible()
    {
        QTemporaryDir dir;
        QVERIFY(writeLongStudy(dir.path(), "1.2.826.0.1.99.75", "20261201", 1));
        MainWindow w;
        w.resize(1300, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        Viewport* first = w.activeViewport();
        QTRY_VERIFY(first->currentImage());
        w.setLayoutGrid(1, 3);
        for (Viewport* v : w.visibleViewports())
            if (v != first)
                v->setSeries(first->study(), first->series());
        QTest::qWait(50);
        const auto views = w.visibleViewports();
        QCOMPARE(views.size(), 3);
        // ponto da imagem (fração) que está no centro do quadro
        auto centre = [](Viewport* v) {
            const QPointF p = v->screenToImage(QPointF(v->width() / 2.0, v->height() / 2.0));
            return QPointF(p.x() / v->currentImage()->width, p.y() / v->currentImage()->height);
        };
        auto visible = [](Viewport* v) {
            const QRectF r = v->imageToScreen().mapRect(QRectF(0, 0, v->currentImage()->width, v->currentImage()->height));
            const QRectF in = r.intersected(QRectF(v->rect()));
            return in.width() > 20 && in.height() > 20;
        };
        auto same = [&](const QPointF& a, const QPointF& b) { return QLineF(a, b).length() < 0.02; };
        w.setSyncZoom(true);
        for (Viewport* target : views) {   // qualquer quadro pode ser o ampliado
            views[0]->setViewState(3.0, QPointF(300, -250));
            QVector<QPointF> before;
            for (Viewport* v : views)
                before << centre(v);
            QVERIFY(same(before[0], before[1]) && same(before[0], before[2]));
            emit target->maximizeRequested(target);
            QTest::qWait(20);
            QVERIFY(w.isMaximizedViewport() && visible(target));
            // com o quadro ampliado: zoom e posição, e volta
            target->setViewState(4.0, QPointF(900, 700));
            emit target->maximizeRequested(target);
            QTest::qWait(20);
            QCOMPARE(w.visibleViewports().size(), 3);
            for (int i = 0; i < 3; ++i) {
                QVERIFY2(visible(views[i]), qPrintable(QStringLiteral("quadro %1 sem imagem").arg(i)));
                QVERIFY2(same(centre(views[i]), before[i]), qPrintable(QStringLiteral("quadro %1 mudou de posição").arg(i)));
                QCOMPARE(views[i]->zoom(), 3.0);
            }
        }
        // o quadro que encolhe continua mostrando o mesmo ponto
        const QPointF c0 = centre(views[0]);
        w.resize(800, 420);
        QTest::qWait(50);
        QVERIFY(same(centre(views[0]), c0) && visible(views[0]) && visible(views[2]));
        // imagem quase fora de um quadro largo não some num estreito
        w.setSyncZoom(false);
        w.resize(1300, 700);
        QTest::qWait(50);
        views[0]->hide();
        views[0]->setGeometry(0, 0, 1200, 300);
        views[0]->show();
        w.setSyncZoom(true);
        views[0]->setViewState(1.0, QPointF(650, 0));
        QVERIFY(visible(views[1]) && visible(views[2]));
        w.setSyncZoom(false);
    }

    // Distância em 3D: clique, rolagem, clique
    void length3d()
    {
        QTemporaryDir dir;
        QVERIFY(writeLongStudy(dir.path(), "1.2.826.0.1.99.74", "20261201", 1));   // 12 cortes a cada 3 mm, 1 mm/pixel
        MeasurementStore::clearAll();
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        w.setTool(Tool::Length);
        const int gap = QApplication::doubleClickInterval() + 50;
        auto at = [&](double x, double y) { return v->imageToScreen().map(QPointF(x, y)).toPoint(); };
        auto click = [&](double x, double y) { QTest::mouseClick(v, Qt::LeftButton, Qt::NoModifier, at(x, y)); };
        auto wheel = [&](int steps) {
            for (int i = 0; i < std::abs(steps); ++i) {
                const QPointF c = v->rect().center();
                QWheelEvent e(c, v->mapToGlobal(c), QPoint(), QPoint(0, steps > 0 ? -120 : 120), Qt::NoButton, Qt::NoModifier,
                              Qt::NoScrollPhase, false);
                QApplication::sendEvent(v, &e);
            }
        };
        v->setIndex(2);
        click(8, 8);
        QCOMPARE(MeasurementStore::all().size(), 0);   // só o 1º ponto
        wheel(4);
        QCOMPARE(v->index(), 6);
        QTest::qWait(gap);
        click(12, 11);                                  // 4 mm, 3 mm e 12 mm entre os cortes = 13 mm
        QCOMPARE(MeasurementStore::all().size(), 1);
        Measurement m = MeasurementStore::all().first();
        QVERIFY(m.spatial);
        QCOMPARE(m.imageKey, v->currentImageKey());
        QVERIFY2(std::abs(m.diametersMm.at(0) - 13.0) < 0.1, qPrintable(QString::number(m.diametersMm.at(0))));
        QVERIFY(m.summary.first().endsWith(QStringLiteral("mm (3D)")));
        QVERIFY2(m.context.contains(QStringLiteral("Im 3→7")), qPrintable(m.context));
        const QString shot = qEnvironmentVariable("LAUDO_SHOT_3D");
        if (!shot.isEmpty())
            w.grab().save(shot);

        // a linha aparece nos cortes entre os pontos, não fora deles
        auto yellow = [&]() {
            const QImage im = v->grab().toImage();
            int n = 0;
            for (int y = 0; y < im.height(); ++y)
                for (int x = 0; x < im.width(); ++x) {
                    n += im.pixelColor(x, y) == QColor(120, 255, 120);   // cor exata da selecionada (a suavização das
                                                                         // letras cria outros tons parecidos)
                }
            return n;
        };
        QVERIFY2(yellow() > 20, qPrintable(QString::number(yellow())));
        v->setIndex(4);
        QVERIFY2(yellow() > 20, qPrintable(QString::number(yellow())));
        v->setIndex(2);
        QVERIFY2(yellow() > 20, qPrintable(QString::number(yellow())));
        v->setIndex(1);
        QCOMPARE(yellow(), 0);
        v->setIndex(7);
        QCOMPARE(yellow(), 0);

        // gravação (recuperação) e cópia mantêm o valor
        const auto back = measure::fromJson(measure::toJson({m}));
        QCOMPARE(back.size(), 1);
        QVERIFY(back[0].spatial && std::abs((back[0].w1 - back[0].w0).length() - m.diametersMm[0]) < 1e-6);
        v->setIndex(6);
        QVERIFY(v->copySelectedMeasurement());
        v->setIndex(9);
        QVERIFY(v->pasteMeasurement());
        QCOMPARE(MeasurementStore::all().size(), 2);
        QVERIFY(std::abs(MeasurementStore::all().last().diametersMm.at(0) - m.diametersMm[0]) < 1e-6);
        MeasurementStore::removeBySeq(MeasurementStore::all().last().seq);

        // ajustar o ponto deste corte refaz a distância: 0, 3 e 12 mm
        v->setIndex(6);
        QTest::qWait(gap);
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, v->imageToScreen().map(m.pts[1]).toPoint());
        QTest::mouseMove(v, at(8, 11));
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, at(8, 11));
        QVERIFY2(std::abs(MeasurementStore::all().first().diametersMm.at(0) - std::sqrt(153.0)) < 0.1,
                 qPrintable(QString::number(MeasurementStore::all().first().diametersMm.at(0))));
        MeasurementStore::clearAll();

        // clique e clique no mesmo corte: distância comum; reta perpendicular aos cortes, no mesmo ponto da tela
        QTest::qWait(gap);
        click(5, 20);
        QTest::qWait(gap);
        click(15, 20);
        QCOMPARE(MeasurementStore::all().size(), 1);
        QVERIFY(!MeasurementStore::all().first().spatial);
        QVERIFY(std::abs(MeasurementStore::all().first().diametersMm.at(0) - 10) < 0.1);
        MeasurementStore::clearAll();
        QTest::qWait(gap);
        click(20, 20);
        wheel(3);
        QTest::mouseDClick(v, Qt::LeftButton, Qt::NoModifier, at(20, 20));   // rápido: chega como duplo clique
        QCOMPARE(MeasurementStore::all().size(), 1);
        QVERIFY(std::abs(MeasurementStore::all().first().diametersMm.at(0) - 9) < 0.01);
        MeasurementStore::clearAll();

        // desistir: Esc, clique direito ou duplo clique
        QTest::qWait(gap);
        click(20, 20);
        QTest::keyClick(v, Qt::Key_Escape);
        QTest::qWait(gap);
        click(10, 10);
        QTest::mouseClick(v, Qt::RightButton, Qt::NoModifier, at(12, 12));
        QTest::qWait(gap);
        click(14, 14);   // é um novo 1º ponto
        QCOMPARE(MeasurementStore::all().size(), 0);
        QTest::keyClick(v, Qt::Key_Escape);
        // arrastar continua como antes
        QTest::qWait(gap);
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, at(5, 5));
        QTest::mouseMove(v, at(15, 5));
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, at(15, 5));
        QCOMPARE(MeasurementStore::all().size(), 1);
        QVERIFY(!MeasurementStore::all().first().spatial);
        MeasurementStore::clearAll();
        w.setTool(Tool::WindowLevel);
    }

    void closeStudyAndLayouts()
    {
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        const QString folder = m_dir.filePath(QStringLiteral("multi"));
        auto load = [&]() {
            QSignalSpy loaded(&w, &MainWindow::loadFinished);
            w.loadPaths({folder});
            return loaded.wait(20000);
        };
        QVERIFY(load());
        QCOMPARE(int(w.studies().size()), 1);
        const QString uid = w.studies().front()->studyUid;
        studylayout::remove(uid);
        // distribuição própria: 2 × 2, série 4 no 1º quadro, na 2ª imagem
        w.chooseLayout(2, 2);
        const StudyPtr st = w.studies().front();
        Viewport* v0 = w.visibleViewports()[0];
        v0->setSeries(st, st->series[3], 1);
        QTest::mouseClick(w.visibleViewports()[1], Qt::LeftButton, Qt::NoModifier, QPoint(5, 5));

        // salvar com nome (vários layouts)
        const size_t before = appSettings().viewProtocols.size();
        const int idx = w.saveLayoutAs(QStringLiteral("Teste 2x2"), false);
        QVERIFY(idx >= 0);
        QCOMPARE(appSettings().viewProtocols.size(), before + 1);
        QCOMPARE(appSettings().viewProtocols[size_t(idx)].rows, 2);
        QVERIFY(!appSettings().viewProtocols[size_t(idx)].autoApply);
        QCOMPARE(w.saveLayoutAs(QStringLiteral("teste 2x2"), false), idx);   // mesmo nome: substitui
        QCOMPARE(w.saveLayoutAs(QStringLiteral("Outro"), false), int(before) + 1);
        QCOMPARE(appSettings().viewProtocols.size(), before + 2);

        // fechar o exame sem fechar o programa
        auto* close = w.findChild<QAction*>(QStringLiteral("fechar_exame"));
        QVERIFY(close);
        QCOMPARE(close->shortcut(), QKeySequence(QStringLiteral("Ctrl+W")));
        close->trigger();
        QVERIFY(w.studies().empty());
        QVERIFY(w.welcomeVisible());
        for (Viewport* v : w.visibleViewports())
            QVERIFY(!v->series());
        studylayout::Layout saved;
        QVERIFY(studylayout::load(uid, &saved));
        QCOMPARE(saved.rows, 2);
        QCOMPARE(saved.cells[0].seriesUid, st->series[3]->seriesUid);

        // muda a grade e reabre: volta como estava
        w.setLayoutGrid(1, 1);
        QVERIFY(load());
        QCOMPARE(w.layoutRows(), 2);
        QCOMPARE(w.layoutCols(), 2);
        Viewport* r0 = w.visibleViewports()[0];
        QVERIFY(r0->series());
        QCOMPARE(r0->series()->seriesUid, st->series[3]->seriesUid);
        QCOMPARE(r0->index(), 1);
        QCOMPARE(w.activeViewport(), w.visibleViewports()[1]);

        // layout salvo aplicado em outro momento
        w.setLayoutGrid(1, 1);
        QVERIFY(w.applyViewProtocol(idx));
        QCOMPARE(w.layoutRows(), 2);
        QCOMPARE(w.visibleViewports()[0]->series()->description, st->series[3]->description);

        // limpeza
        w.closeAllStudies();
        QVERIFY(w.studies().empty());
        studylayout::remove(uid);
        QSettings().remove(QStringLiteral("ultimoLayout"));
        auto& list = appSettings().viewProtocols;
        list.erase(list.begin() + long(before), list.end());
        appSettings().save();
    }

    void exportAnonymizedFromViewer()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QTemporaryDir out;
        const QStringList all = w.studyFilesForExport(false);
        QVERIFY(all.size() >= 40);
        QCOMPARE(w.studyFilesForExport(true).size(), int(v->imageCount()));
        QTimer::singleShot(200, &w, [&]() {
            auto* dlg = w.findChild<QDialog*>(QStringLiteral("exportarAnonimizado"));
            QVERIFY(dlg);
            const auto edits = dlg->findChildren<QLineEdit*>();
            QCOMPARE(edits.size(), 3);
            edits[0]->setText(QStringLiteral("CASO AULA"));
            edits[2]->setText(out.path());
            dlg->accept();
        });
        QSignalSpy done(&w, &MainWindow::anonymizedExported);
        w.exportAnonymizedDialog();
        QVERIFY(done.wait(20000));
        QCOMPARE(done.first().at(1).toInt(), all.size());
        const QString folder = done.first().at(0).toString();
        QDirIterator it(folder, {QStringLiteral("*.dcm")}, QDir::Files, QDirIterator::Subdirectories);
        QVERIFY(it.hasNext());
        DcmFileFormat ff;
        QVERIFY(ff.loadFile(it.next().toLocal8Bit().constData()).good());
        OFString name;
        ff.getDataset()->findAndGetOFString(DCM_PatientName, name);
        QCOMPARE(QString::fromLatin1(name.c_str()), QStringLiteral("CASO AULA"));
    }

    void crashRecovery()
    {
        MeasurementStore::clearAll();
        session::clear();
        QString key;
        {
            MainWindow w;
            Viewport* v = open(w);
            QVERIFY(v);
            key = v->currentImageKey();
            Measurement m(Tool::Length, {QPointF(2, 2), QPointF(30, 2)});
            m.summary = {QStringLiteral("28,0 mm")};
            MeasurementStore::add(key, m);
            w.saveSession();
            const QJsonObject o = session::read();
            QVERIFY(!o.value(QStringLiteral("exames")).toArray().isEmpty());
            QCOMPARE(o.value(QStringLiteral("medidas")).toArray().size(), 1);
        }
        // "travou": a marca de em uso ficou ligada
        session::markRunning(true);
        MeasurementStore::clearAll();
        {
            MainWindow w;
            w.resize(1000, 700);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QSignalSpy loaded(&w, &MainWindow::loadFinished);
            QVERIFY(w.offerRecovery(false));
            QVERIFY(loaded.wait(20000));
            QVERIFY(!w.studies().empty());
            QCOMPARE(MeasurementStore::forImage(key).size(), 1);
            QCOMPARE(MeasurementStore::forImage(key)[0].pts[1], QPointF(30, 2));
            QVERIFY(session::wasRunning());   // nesta execução também fica marcada até sair
        }
        // saída normal: não oferece de novo
        session::markRunning(false);
        {
            MainWindow w;
            QVERIFY(!w.offerRecovery(false));
        }
        session::markRunning(false);
        session::clear();
        MeasurementStore::clearAll();
    }

    void roiStatsAndWashout()
    {
        // TC adrenal em 3 fases: sem contraste (20 UH), portal (100 UH) e tardia (50 UH), mesmo referencial
        QTemporaryDir dir;
        const int hu[3] = {20, 100, 50};
        for (int s = 0; s < 3; ++s)
            for (int i = 0; i < 6; ++i) {
                TestImage t;
                t.studyUid = "1.2.826.0.1.99.91";
                t.seriesUid = QByteArray("1.2.826.0.1.99.91.") + QByteArray::number(s + 1);
                t.seriesNumber = s + 1;
                t.instanceNumber = i + 1;
                t.frameOfRef = "1.2.826.0.1.99.91.9";
                t.orientation = "1\\0\\0\\0\\1\\0";
                // a fase portal tem os cortes deslocados 1 mm (escolhe o mais próximo)
                t.position = QByteArray("0\\0\\") + QByteArray::number(-2.0 * i - (s == 1 ? 1.0 : 0.0));
                t.description = QByteArray("FASE ") + QByteArray::number(s + 1);
                const int v = hu[s];
                t.pixel = [v](int x, int y) { return Uint16(v + ((x + y) % 2)); };
                QVERIFY(writeTestImage(dir.filePath(QStringLiteral("%1_%2.dcm").arg(s).arg(i)), t));
            }
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({dir.path()});
        QVERIFY(loaded.wait(20000));
        MeasurementStore::clearAll();
        const StudyPtr st = w.studies().front();
        QCOMPARE(int(st->series.size()), 3);
        const ImageRef& ref = st->series[0]->images[2];
        Measurement roi(Tool::Ellipse, {QPointF(8, 8), QPointF(24, 20)});
        roi.context = QStringLiteral("S1 Im 3 (FASE 1)");
        MeasurementStore::add(ref.key(), roi);
        const Measurement stored = MeasurementStore::forImage(ref.key()).first();
        QCOMPARE(w.propagateRoi(stored), 2);
        QCOMPARE(w.propagateRoi(stored), 0);   // não duplica
        // na fase portal foi para o corte mais próximo (Im 3, a 1 mm), no mesmo lugar
        QVector<Measurement> portal;
        double portalZ = 0;
        for (const ImageRef& r : st->series[1]->images)
            for (const Measurement& m : MeasurementStore::forImage(r.key())) {
                portal << m;
                portalZ = r.position.z;
            }
        QCOMPARE(portal.size(), 1);
        QVERIFY(std::abs(portalZ - ref.position.z) <= 1.01);
        QVERIFY(QLineF(portal[0].pts[0], QPointF(8, 8)).length() < 0.01);

        // janela de estatísticas
        auto* act = w.findChild<QAction*>(QStringLiteral("roi_estatisticas"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+R")));
        act->trigger();
        RoiDialog* d = w.roiDialog();
        QVERIFY(d && d->isVisible());
        QCOMPARE(d->rows().size(), 3);
        QVector<double> means;
        for (const auto& r : d->rows()) {
            QVERIFY(r.stats.count > 50);
            QVERIFY(r.stats.median >= r.stats.min && r.stats.median <= r.stats.max);
            QCOMPARE(int(r.values.size()), r.stats.count);
            means << r.stats.mean;
        }
        std::sort(means.begin(), means.end());
        QVERIFY(std::abs(means[0] - 20.5) < 0.6 && std::abs(means[2] - 100.5) < 0.6);
        QVERIFY(d->tableText(true).startsWith(QStringLiteral("ROI;Local;Área (cm²)")));
        QVERIFY(d->reportText().contains(QStringLiteral("média de")));
        QTemporaryDir out;
        QVERIFY(d->exportCsv(out.filePath(QStringLiteral("rois.csv"))));
        // washout com as 3 ROIs
        d->table()->selectAll();
        double pre = 0, por = 0, del = 0;
        QVERIFY(d->washoutFromSelection(&pre, &por, &del));
        QVERIFY(std::abs(pre - 20.5) < 0.6 && std::abs(por - 100.5) < 0.6 && std::abs(del - 50.5) < 0.6);
        d->findChild<QPushButton*>(QStringLiteral("roiWashout"))->click();
        CalculatorDialog* c = w.calculators();
        QVERIFY(c && c->isVisible());
        QCOMPARE(c->tabs()->tabText(c->tabs()->currentIndex()), QStringLiteral("Washout adrenal"));
        QCOMPARE(c->currentResult().category, QStringLiteral("Compatível com adenoma"));
        // inserir no laudo
        d->findChild<QPushButton*>(QStringLiteral("roiInserirLaudo"))->click();
        QVERIFY(w.reportEditor() && w.reportEditor()->editor()->toPlainText().contains(QStringLiteral("ROI 1")));
        if (!qEnvironmentVariableIsEmpty("LV_CAPTURA")) {
            d->table()->selectRow(0);
            d->grab().save(qEnvironmentVariable("LV_CAPTURA"));
        }
        w.reportEditor()->editor()->clear();
        w.reportEditor()->close();
        MeasurementStore::clearAll();
    }

    void recistTracking()
    {
        recist::remove(QStringLiteral("999"));
        MeasurementStore::clearAll();
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        auto measure = [&](double mm) {
            Measurement m(Tool::Length, {QPointF(2, 2), QPointF(2 + mm * 2, 2)});
            m.diametersMm = {mm};
            m.summary = {QStringLiteral("%1 mm").arg(mm)};
            MeasurementStore::add(v->currentImageKey(), m);
        };
        measure(32);
        auto* act = w.findChild<QAction*>(QStringLiteral("recist_acao"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+R")));
        act->trigger();
        RecistDialog* d = w.recistDialog();
        QVERIFY(d && d->isVisible());
        const int id = d->addLesion(QStringLiteral("fígado, segmento VII"), false);
        QVERIFY(d->useLastMeasurement(id));
        QCOMPARE(d->tracking().exams.size(), size_t(1));
        QCOMPARE(d->tracking().exams[0].diameters.at(id), 32.0);
        // linfonodo: eixo curto da bidimensional
        Measurement bi(Tool::Bidimensional, {QPointF(2, 2), QPointF(40, 2), QPointF(20, 0), QPointF(20, 10)});
        bi.diametersMm = {19, 16};
        MeasurementStore::add(v->currentImageKey(), bi);
        const int node = d->addLesion(QStringLiteral("linfonodo ilíaco"), true);
        QVERIFY(d->useLastMeasurement(node));
        QCOMPARE(d->tracking().exams[0].diameters.at(node), 16.0);
        QCOMPARE(recist::evaluate(d->tracking(), 0).sum, 48.0);

        // exame de controle
        d->setCurrentStudy(QStringLiteral("9.9.9"), QStringLiteral("20270301"));
        measure(20);
        QVERIFY(d->useLastMeasurement(id));
        // linfonodo digitado na tabela (vírgula decimal)
        QTableWidget* t = d->table();
        const int col = t->columnCount() - 1;
        t->item(1, col)->setText(QStringLiteral("10,5"));
        QCOMPARE(d->tracking().exams[1].diameters.at(node), 10.5);
        // 30,5 mm: −36% → RP
        QCOMPARE(recist::evaluate(d->tracking(), 1).overall, recist::Response::PR);
        QCOMPARE(t->item(t->rowCount() - 1, col)->text(), QStringLiteral("RP"));
        d->setNewLesion(true);
        QCOMPARE(recist::evaluate(d->tracking(), 1).overall, recist::Response::PD);
        QVERIFY(d->reportText().contains(QStringLiteral("Lesão nova: sim")));
        d->findChild<QPushButton*>(QStringLiteral("recistInserirLaudo"))->click();
        QVERIFY(w.reportEditor()->editor()->toPlainText().contains(QStringLiteral("AVALIAÇÃO DE RESPOSTA (RECIST 1.1)")));
        d->setNewLesion(false);
        if (!qEnvironmentVariableIsEmpty("LV_CAPTURA"))
            d->grab().save(qEnvironmentVariable("LV_CAPTURA"));
        // gravado por paciente
        const recist::Tracking saved = recist::load(QStringLiteral("999"));
        QCOMPARE(saved.exams.size(), size_t(2));
        QCOMPARE(saved.lesions.size(), size_t(2));
        w.reportEditor()->editor()->clear();
        w.reportEditor()->close();
        recist::remove(QStringLiteral("999"));
        MeasurementStore::clearAll();
    }

    void compareWithPriorFromLibrary()
    {
        // TC atual e anterior do mesmo paciente, sem referência comum; a anatomia do anterior está 30 mm acima
        auto radius = [](double z) { return 40 + 0.15 * (z + 200) + 25 * std::exp(-std::pow((z + 100) / 20, 2)); };
        QTemporaryDir curDir, priorDir, lib;
        auto write = [&](const QTemporaryDir& d, const QByteArray& study, const QByteArray& date, const QByteArray& frame,
                         double shift, double start) {
            for (int i = 0; i < 40; ++i) {
                TestImage t;
                t.studyUid = study;
                t.seriesUid = study + ".1";
                t.studyDate = date;
                t.patientId = "CMP1";
                t.frameOfRef = frame;
                t.description = "ABDOME";
                t.rows = t.cols = 64;
                t.pixelSpacing = "5\\5";
                t.instanceNumber = i + 1;
                t.orientation = "1\\0\\0\\0\\1\\0";
                const double z = start + 5.0 * i;
                t.position = QByteArray("-160\\-160\\") + QByteArray::number(z);
                const double r = radius(z - shift), bone = (z - shift > -150 && z - shift < -60) ? r / 3 : 0;
                t.pixel = [r, bone](int x, int y) {
                    const double d = std::hypot((x - 32) * 5.0, (y - 32) * 5.0);
                    return Uint16(d < bone ? 1624 : d < r ? 1064 : 24);   // osso 600, partes moles 40, ar -1000 UH
                };
                t.extra = [](DcmDataset* ds) {
                    ds->putAndInsertString(DCM_RescaleIntercept, "-1024");
                    ds->putAndInsertString(DCM_RescaleSlope, "1");
                };
                if (!writeTestImage(d.filePath(QStringLiteral("%1.dcm").arg(i)), t))
                    return false;
            }
            return true;
        };
        QVERIFY(write(curDir, "1.2.826.0.1.99.95", "20261205", "1.2.826.0.1.99.95.9", 0, -195));
        QVERIFY(write(priorDir, "1.2.826.0.1.99.96", "20260605", "1.2.826.0.1.99.96.9", 30, -165));
        const QString oldLib = appSettings().libraryDir;
        appSettings().libraryDir = lib.path();
        {
            MainWindow w;
            w.resize(1000, 700);
            w.show();
            QVERIFY(QTest::qWaitForWindowExposed(&w));
            QVERIFY(w.studyDatabase());
            QCOMPARE(w.studyDatabase()->importFiles(DicomIndexer::collectFiles({priorDir.path()}), true).imported, 40);
            QSignalSpy loaded(&w, &MainWindow::loadFinished);
            w.loadPaths({curDir.path()});
            QVERIFY(loaded.wait(20000));
            QCOMPARE(int(w.studies().size()), 1);
            const auto cands = w.priorCandidates();
            QCOMPARE(cands.size(), 1);
            QVERIFY(!cands[0].open);
            Viewport* v = w.activeViewport();
            v->setIndex(20);
            QSignalSpy aligned(&w, &MainWindow::comparisonAligned);
            QVERIFY(w.compareWithPrior());   // abre o anterior da biblioteca e compara quando terminar
            QVERIFY(aligned.wait(30000));
            QCOMPARE(int(w.studies().size()), 2);
            QVERIFY(aligned.first().at(0).toBool());
            QVERIFY2(std::abs(aligned.first().at(1).toDouble() - 30) <= 3, qPrintable(aligned.first().at(1).toString()));
            const auto vps = w.visibleViewports();
            QCOMPARE(vps.size(), 2);
            QVERIFY(vps[1]->caption().startsWith(QStringLiteral("ANTERIOR 05/06/2026 (há 6 meses)")));
            // a mesma anatomia nos dois quadros: posição do anterior = atual + 30 mm
            const Vec3 n(0, 0, 1);
            double a = 0, b = 0;
            QVERIFY(vps[0]->currentKey(n, a) && vps[1]->currentKey(n, b));
            QVERIFY2(std::abs(b - a - 30) <= 5, qPrintable(QStringLiteral("%1 %2").arg(a).arg(b)));
            // rolar o atual leva o anterior junto, mantendo o alinhamento
            vps[0]->setIndex(vps[0]->index() + 4);
            QVERIFY(vps[0]->currentKey(n, a) && vps[1]->currentKey(n, b));
            QVERIFY(std::abs(b - a - 30) <= 5);
            // alinhamento manual: desliga e religa o vínculo
            w.toggleManualAlign();
            vps[1]->setIndex(vps[1]->index() + 2);
            w.toggleManualAlign();
            double a2 = 0, b2 = 0;
            vps[0]->setIndex(vps[0]->index() - 3);
            QVERIFY(vps[0]->currentKey(n, a2) && vps[1]->currentKey(n, b2));
            QVERIFY(std::abs((b2 - a2) - (b - a) - 10) <= 5.1);
            if (!qEnvironmentVariableIsEmpty("LV_CAPTURA"))
                w.grab().save(qEnvironmentVariable("LV_CAPTURA"));
        }
        appSettings().libraryDir = oldLib;
    }

    void reportEditor()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        MeasurementStore::clearAll();
        KeyImageStore::instance().clear();
        Measurement m(Tool::Length, {QPointF(2, 2), QPointF(20, 2)});
        m.context = QStringLiteral("S1 Im 1");
        m.summary = {QStringLiteral("18,0 mm")};
        MeasurementStore::add(v->currentImageKey(), m);
        auto* act = w.findChild<QAction*>(QStringLiteral("laudo_acao"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+E")));
        act->trigger();
        ReportEditor* r = w.reportEditor();
        QVERIFY(r && r->isVisible());
        QVERIFY(r->windowTitle().contains(QStringLiteral("TESTE PACIENTE")));
        QTextEdit* ed = r->editor();
        ed->clear();
        // modelo de TC (o exame de teste é CT) com a medida no lugar de {medidas}
        const int tc = r->templateBox()->findText(QStringLiteral("TC de abdome total"));
        QVERIFY(tc >= 0);
        r->applyTemplate(tc, false);
        QVERIFY(ed->toPlainText().startsWith(QStringLiteral("TOMOGRAFIA COMPUTADORIZADA DO ABDOME TOTAL")));
        QVERIFY(ed->toPlainText().contains(QStringLiteral("Distância")));
        QVERIFY(!ed->toPlainText().contains(QStringLiteral("{medidas}")));
        // macro: @normal + espaço
        QTextCursor c = ed->textCursor();
        c.movePosition(QTextCursor::End);
        ed->setTextCursor(c);
        ed->setFocus();
        QTest::keyClicks(ed, QStringLiteral("@normal"));
        QTest::keyClick(ed, Qt::Key_Space);
        QVERIFY(ed->toPlainText().contains(QStringLiteral("Exame dentro dos limites da normalidade. ")));
        QVERIFY(!ed->toPlainText().contains(QStringLiteral("@normal")));
        // imagens-chave
        KeyImage k;
        k.context = QStringLiteral("S1 Im 1");
        k.image = QImage(64, 64, QImage::Format_RGB32);
        k.image.fill(Qt::gray);
        KeyImageStore::instance().add(k);
        r->insertKeyImages();
        QVERIFY(ed->toHtml().contains(QStringLiteral("<img")));
        // resultado da calculadora no laudo
        w.openCalculators(QStringLiteral("Lung-RADS"));
        w.calculators()->findChild<QDoubleSpinBox*>(QStringLiteral("lungTamanho"))->setValue(7);
        w.calculators()->findChild<QPushButton*>(QStringLiteral("inserirNoLaudo"))->click();
        QVERIFY(ed->toPlainText().contains(QStringLiteral("Lung-RADS 3")));
        if (!qEnvironmentVariableIsEmpty("LV_CAPTURA"))
            r->grab().save(qEnvironmentVariable("LV_CAPTURA"));
        // exportar
        QTemporaryDir dir;
        QVERIFY(r->exportPdf(dir.filePath(QStringLiteral("l.pdf"))));
        QVERIFY(r->exportDocx(dir.filePath(QStringLiteral("l.docx"))));
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("l.pdf"))).size() > 2000);
        QVERIFY(QFileInfo(dir.filePath(QStringLiteral("l.docx"))).size() > 1000);
        QVERIFY(r->footerText().contains(QStringLiteral("ANVISA")));
        QVERIFY(r->headerLines().join(QLatin1Char(' ')).contains(QStringLiteral("TESTE PACIENTE")));
        // rascunho: volta ao reabrir o mesmo exame
        const QString text = ed->toPlainText();
        r->saveDraft();
        r->setStudy(QStringLiteral("outro"), report::Context());
        QVERIFY(ed->toPlainText().isEmpty());
        w.openReport();
        QCOMPARE(ed->toPlainText(), text);
        ed->clear();
        r->saveDraft();
        r->close();
        MeasurementStore::clearAll();
        KeyImageStore::instance().clear();
    }

    void textAnnotation()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        w.chooseLayout(1, 1);
        QTRY_VERIFY(v->isVisible());
        MeasurementStore::clearAll();
        QString answer = QStringLiteral("Lesão A\nhipodensa");
        QString asked;
        Viewport::s_textPrompt = [&](QWidget*, const QString& title) {
            asked = title;
            return answer;
        };
        auto* act = w.findChild<QAction*>(QStringLiteral("ferramenta_texto"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Shift+T")));
        act->trigger();
        const QPoint c = v->rect().center();
        // clique simples: só o texto
        QTest::mousePress(v, Qt::LeftButton, {}, c);
        QTest::mouseRelease(v, Qt::LeftButton, {}, c);
        QCOMPARE(asked, QStringLiteral("Texto"));
        auto list = MeasurementStore::all();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].type, Tool::Text);
        QCOMPARE(list[0].pts.size(), 1);
        QCOMPARE(list[0].text, QStringLiteral("Lesão A\nhipodensa"));
        QCOMPARE(list[0].summary, (QStringList{QStringLiteral("Lesão A"), QStringLiteral("hipodensa")}));
        // arrastar: seta da ponta até o texto
        answer = QStringLiteral("cisto");
        const QPoint tip = c + QPoint(-80, 50), tail = tip + QPoint(60, -40);
        auto drag = [&](QPoint from, QPoint to) {
            QTest::mousePress(v, Qt::LeftButton, {}, from);
            QMouseEvent move(QEvent::MouseMove, QPointF(to), v->mapToGlobal(QPointF(to)), Qt::NoButton, Qt::LeftButton,
                             Qt::NoModifier);
            QApplication::sendEvent(v, &move);
            QTest::mouseRelease(v, Qt::LeftButton, {}, to);
        };
        drag(tip, tail);
        QCOMPARE(asked, QStringLiteral("Seta com texto"));
        list = MeasurementStore::all();
        QCOMPARE(list.size(), 2);
        QCOMPARE(list[1].pts.size(), 2);
        QCOMPARE(list[1].text, QStringLiteral("cisto"));
        // arrastar o texto já colocado o move (sem pedir texto de novo)
        asked.clear();
        const QPointF before = MeasurementStore::all()[0].pts[0];
        drag(c, c + QPoint(30, 20));
        QVERIFY(asked.isEmpty());
        QCOMPARE(MeasurementStore::all().size(), 2);
        QVERIFY(MeasurementStore::all()[0].pts[0] != before);
        QCOMPARE(MeasurementStore::all()[0].text, QStringLiteral("Lesão A\nhipodensa"));
        // texto vazio (ou cancelar) não cria nada
        answer = QStringLiteral("   ");
        QTest::mousePress(v, Qt::LeftButton, {}, c + QPoint(-120, -90));
        QTest::mouseRelease(v, Qt::LeftButton, {}, c + QPoint(-120, -90));
        QCOMPARE(MeasurementStore::all().size(), 2);
        // desenha sem erro (com e sem seta)
        v->repaint();
        if (!qEnvironmentVariableIsEmpty("LV_CAPTURA"))
            v->grab().save(qEnvironmentVariable("LV_CAPTURA"));
        Viewport::s_textPrompt = nullptr;
        MeasurementStore::clearAll();
        w.setTool(Tool::WindowLevel);
    }

    void curvedMprFromPolyline()
    {
        qputenv("LV_SEM_DIALOGOS", "1");
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        w.chooseLayout(1, 1);
        QTRY_VERIFY(v->isVisible() && v->currentImage());
        MeasurementStore::clearAll();
        auto* act = w.findChild<QAction*>(QStringLiteral("mpr_curvo"));
        QVERIFY(act);
        QCOMPARE(act->shortcut(), QKeySequence(QStringLiteral("Ctrl+Shift+U")));
        QVERIFY(!w.openCurvedMpr());   // sem trajeto desenhado: só orienta
        // trajeto em "L" sobre a imagem (pixels)
        Measurement m(Tool::Polyline, {QPointF(4, 4), QPointF(16, 10), QPointF(28, 26)});
        MeasurementStore::add(v->currentImageKey(), m);
        QSignalSpy ready(&w, &MainWindow::curvedMprReady);
        QVERIFY(w.openCurvedMpr());
        QVERIFY(ready.wait(20000) || ready.count() == 1);
        const QString uid = ready.first().first().toString();
        QVERIFY(uid.startsWith(QStringLiteral("cpr:")));
        QCOMPARE(w.visibleViewports().size(), 2);
        Viewport* t = w.activeViewport();
        QVERIFY(t != v);
        QCOMPARE(t->series()->seriesUid, uid);
        QCOMPARE(int(t->series()->images.size()), 18);
        QTRY_VERIFY(t->currentImage());
        QVERIFY(t->currentImage()->spacingNote.contains(QStringLiteral("rotação 0°")));
        QVERIFY(t->currentImage()->height > 20);
        MeasurementStore::clearAll();
        qunsetenv("LV_SEM_DIALOGOS");
    }

    void doubleClickMaximize()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        w.chooseLayout(1, 2);
        QTRY_VERIFY(v->isVisible());
        int visible = 0;
        for (Viewport* x : w.findChildren<Viewport*>())
            visible += x->isVisible();
        QCOMPARE(visible, 2);
        // quadros com zoom e posição próprios, que devem voltar iguais
        Viewport* other = nullptr;
        for (Viewport* x : w.visibleViewports())
            if (x != v)
                other = x;
        QVERIFY(other);
        const QString otherSeries = other->series() ? other->series()->seriesUid : QString();
        QTRY_VERIFY(v->width() < v->parentWidget()->width() * 0.6);   // layout já acomodado
        v->setViewState(2.5, QPointF(40, -25));
        other->setViewState(1.7, QPointF(-10, 12));
        w.setTool(Tool::Length);   // também com uma ferramenta de medida
        const QPoint c = v->rect().center();
        QTest::mouseDClick(v, Qt::LeftButton, {}, c);
        QTRY_COMPARE(w.visibleViewports().size(), 1);
        QVERIFY(v->isVisible());
        QVERIFY(w.isMaximizedViewport());
        // ocupa todo o espaço dos quadros (sem esconder painéis e barras), imagem ajustada e centralizada
        QTRY_VERIFY2(v->width() >= v->parentWidget()->width() - 2 && v->height() >= v->parentWidget()->height() - 2,
                     qPrintable(QStringLiteral("%1x%2 em %3x%4").arg(v->width()).arg(v->height())
                                    .arg(v->parentWidget()->width()).arg(v->parentWidget()->height())));
        QCOMPARE(v->zoom(), 1.0);
        QCOMPARE(v->pan(), QPointF());
        auto* dock = w.findChild<QDockWidget*>(QStringLiteral("seriesDock"));
        QVERIFY(dock && dock->isVisible());
        QVERIFY(!w.isFullScreen());
        QTest::mouseDClick(v, Qt::LeftButton, {}, v->rect().center());
        QTRY_COMPARE(w.visibleViewports().size(), 2);
        QTRY_VERIFY(v->width() < v->parentWidget()->width() * 0.6);
        QCOMPARE(v->zoom(), 2.5);
        QTRY_VERIFY(QLineF(v->pan(), QPointF(40, -25)).length() < 1e-6);   // quando o quadro volta ao tamanho dele
        QCOMPARE(other->zoom(), 1.7);
        QTRY_VERIFY(QLineF(other->pan(), QPointF(-10, 12)).length() < 1e-6);
        QCOMPARE(other->series() ? other->series()->seriesUid : QString(), otherSeries);
        QCOMPARE(w.visibleViewports().first(), v);
        // também com um quadro só (1 × 1): continua um quadro
        w.chooseLayout(1, 1);
        QTest::mouseDClick(v, Qt::LeftButton, {}, c);
        QVERIFY(w.isMaximizedViewport());
        QTest::mouseDClick(v, Qt::LeftButton, {}, c);
        QVERIFY(!w.isMaximizedViewport());
        QCOMPARE(w.visibleViewports().size(), 1);
        w.chooseLayout(1, 2);
        // a sonda do primeiro clique não fica
        w.setTool(Tool::Probe);
        const int before = MeasurementStore::all().size();
        QTest::mouseDClick(v, Qt::LeftButton, {}, c);
        QCOMPARE(MeasurementStore::all().size(), before);
        QTest::mouseDClick(v, Qt::LeftButton, {}, c);
        w.setTool(Tool::WindowLevel);
    }

    void rightClickSeriesMenu()
    {
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.filePath(QStringLiteral("multi"))});
        QVERIFY(loaded.wait(20000));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        const QString first = v->series()->seriesUid;
        // menu montado com as 5 séries, a atual marcada
        QMenu* menu = w.buildSeriesMenu(v);
        QCOMPARE(menu->actions().size(), 5);
        int checked = 0;
        for (QAction* a : menu->actions())
            checked += a->isChecked() && a->data().toString() == first;
        QCOMPARE(checked, 1);
        QVERIFY(menu->actions().at(2)->text().contains(QStringLiteral("SERIE 3")));
        QVERIFY(menu->actions().at(2)->text().contains(QStringLiteral("3 imagens")));
        delete menu;
        // clique simples com o botão direito abre o menu; escolher troca a série do quadro
        QTest::mouseClick(v, Qt::RightButton, {}, v->rect().center());
        QMenu* popup = nullptr;
        QTRY_VERIFY((popup = w.findChild<QMenu*>(QStringLiteral("menuSeries"))) && popup->isVisible());
        QAction* target = popup->actions().at(3);
        const QString uid = target->data().toString();
        QVERIFY(uid != first);
        target->trigger();
        popup->close();
        QTRY_COMPARE(v->series()->seriesUid, uid);
        // arrastar com o botão direito (zoom) não abre o menu
        QTRY_VERIFY(!w.findChild<QMenu*>(QStringLiteral("menuSeries")));
        QTest::mousePress(v, Qt::RightButton, {}, v->rect().center());
        QTest::mouseMove(v, v->rect().center() + QPoint(0, 30));
        QTest::mouseRelease(v, Qt::RightButton, {}, v->rect().center() + QPoint(0, 30));
        QTest::qWait(50);
        QVERIFY(!w.findChild<QMenu*>(QStringLiteral("menuSeries")));
        // clique demorado (botão segurado) e com o botão direito fazendo distância também abrem o menu
        w.setButtonTool(Qt::RightButton, Tool::Length);
        QTest::mousePress(v, Qt::RightButton, {}, v->rect().center());
        QTest::qWait(700);
        QTest::mouseRelease(v, Qt::RightButton, {}, v->rect().center() + QPoint(2, 1));
        QTRY_VERIFY((popup = w.findChild<QMenu*>(QStringLiteral("menuSeries"))) && popup->isVisible());
        popup->close();
        QCOMPARE(MeasurementStore::forImage(v->currentRef()->key()).size(), 0);
        w.setButtonTool(Qt::RightButton, Tool::Zoom);
    }

    void obliqueInViewport()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        w.chooseLayout(1, 1);
        MeasurementStore::clearAll();
        // os botões de inclinação antigos não existem mais
        QVERIFY(!w.findChild<QAction*>(QStringLiteral("inclinar_cima")));
        QVERIFY(!w.findChild<QSpinBox*>(QStringLiteral("passoInclinacao")));

        // órbita programática: 30° em torno do eixo vertical da tela, no próprio quadro (série original → oblíquo)
        const ImagePtr img0 = v->currentImage();
        const Vec3 row0 = img0->rowDir, col0 = img0->colDir;
        Vec3 pivot;
        QVERIFY(v->worldAt(v->rect().center(), pivot));
        QSignalSpy ready(&w, &MainWindow::mprReady);
        QVERIFY(w.swivelPlane(v, 30, 0));
        QTRY_VERIFY(ready.count() >= 1);
        QCOMPARE(w.layoutRows() * w.layoutCols(), 1);   // fica no mesmo quadro
        mpr::Spec spec;
        QVERIFY(mpr::parseSeries(v->series(), &spec));
        QVERIFY(mpr::isOblique(spec.plane));
        QTRY_VERIFY(v->currentImage() && v->currentImage() != img0);
        ImagePtr t = v->currentImage();
        auto deg = [](const Vec3& a, const Vec3& b) { return std::acos(std::clamp(a.normalized().dot(b.normalized()), -1.0, 1.0)) * 180 / M_PI; };
        QVERIFY2(std::abs(deg(t->rowDir, row0) - 30) < 0.5, qPrintable(QString::number(deg(t->rowDir, row0))));
        QVERIFY(std::abs(t->colDir.dot(col0) - 1) < 1e-3);   // eixo vertical da tela fixo
        // o centro do quadro continua no mesmo ponto (órbita em torno do pivô)
        Vec3 c1;
        QVERIFY(v->worldAt(v->rect().center(), c1));
        QVERIFY2((c1 - pivot).length() < 1.5, qPrintable(QString::number((c1 - pivot).length())));

        // inclinar 15° em torno do eixo horizontal e girar 90° no plano
        const Vec3 row1 = t->rowDir, col1 = t->colDir;
        ready.clear();
        QVERIFY(w.swivelPlane(v, 0, 15));
        QTRY_VERIFY(ready.count() >= 1);
        QTRY_VERIFY(v->currentImage() && v->currentImage() != t);
        t = v->currentImage();
        QVERIFY(std::abs(t->rowDir.dot(row1) - 1) < 1e-3);
        QVERIFY2(std::abs(deg(t->colDir, col1) - 15) < 0.5, qPrintable(QString::number(deg(t->colDir, col1))));
        const Vec3 col2 = t->colDir;
        ready.clear();
        QVERIFY(w.swivelPlane(v, 0, 0, 90));
        QTRY_VERIFY(ready.count() >= 1);
        QTRY_VERIFY(v->currentImage() && std::abs(v->currentImage()->rowDir.dot(col2)) > 0.99);

        // ferramenta pelo botão: o clique fixa o pivô fora do centro; arrastar na horizontal gira o plano em torno
        // dele (graus proporcionais ao arraste) e o ponto clicado continua no mesmo lugar da tela
        auto* action = w.findChild<QAction*>(QStringLiteral("plano_obliquo"));
        QVERIFY(action);
        QCOMPARE(action->shortcut(), QKeySequence(QStringLiteral("Shift+B")));
        QCOMPARE(action->iconText(), QStringLiteral("Pivotar"));
        w.setReconPlane(int(mpr::Plane::Axial));
        QTRY_VERIFY(v->currentImage() && std::abs(v->currentImage()->rowDir.x - 1) < 1e-6);
        const Vec3 rowA = v->currentImage()->rowDir;
        const ImagePtr before = v->currentImage();
        action->trigger();
        QVERIFY(w.obliqueToolArmed());
        QVERIFY(!w.swivelPivot(nullptr, nullptr));
        const QPoint c = v->rect().center() + QPoint(-v->width() / 6, v->height() / 8);
        Vec3 clicked;
        QVERIFY(v->worldAt(c, clicked));
        QTest::mousePress(v, Qt::LeftButton, {}, c);
        Viewport* pivotView = nullptr;
        Vec3 pivotAt;
        QVERIFY(w.swivelPivot(&pivotView, &pivotAt));
        QCOMPARE(pivotView, v);
        QVERIFY((pivotAt - clicked).length() < 1e-6);
        for (int i = 1; i <= 4; ++i) {
            QTest::mouseMove(v, c + QPoint(i * 15, 0));
            QTest::qWait(60);
        }
        QTest::mouseRelease(v, Qt::LeftButton, {}, c + QPoint(60, 0));
        QTRY_VERIFY(v->currentImage() && v->currentImage() != before);
        QTRY_VERIFY2(std::abs(deg(v->currentImage()->rowDir, rowA) - 60 * 0.35) < 1,
                     qPrintable(QString::number(deg(v->currentImage()->rowDir, rowA))));
        {
            // o ponto fixo continua sob o lugar do clique e no corte mostrado
            QPointF sp;
            double dist = 99;
            QVERIFY(v->screenOf(clicked, &sp, &dist));
            QVERIFY2(QLineF(sp, QPointF(c)).length() < 1.5, qPrintable(QStringLiteral("%1 %2").arg(sp.x()).arg(sp.y())));
            QVERIFY2(dist < 1.5, qPrintable(QString::number(dist)));
        }
        QImage shot = v->grab().toImage();
        QVERIFY(!shot.isNull());   // marca do pivô desenhada sem erro
        // Passando dos extremos (45°, 90°): a apresentação da tela não troca sozinha (sem girar/espelhar a imagem)
        // e cada passo de 30° move o eixo vertical da tela exatamente 30° (giro contínuo, sem salto)
        {
            Vec3 pv;
            QVERIFY(v->worldAt(v->rect().center(), pv));
            const int rot0 = v->rotation();
            const bool flipH0 = v->flippedH();
            auto screenDown = [v]() {
                Vec3 a, b;
                v->worldAt(v->rect().center(), a);
                v->worldAt(v->rect().center() + QPoint(0, 50), b);
                return (b - a).normalized();
            };
            Vec3 down = screenDown();
            for (int step = 1; step <= 4; ++step) {
                const ImagePtr prev = v->currentImage();
                ready.clear();
                QVERIFY(w.swivelPlane(v, 0, 30, 0, &pv));
                QTRY_VERIFY(ready.count() >= 1);
                QTRY_VERIFY(v->currentImage() && v->currentImage() != prev);
                QCOMPARE(v->rotation(), rot0);
                QCOMPARE(v->flippedH(), flipH0);
                const Vec3 d2 = screenDown();
                QVERIFY2(std::abs(deg(d2, down) - 30) < 1,
                         qPrintable(QStringLiteral("passo %1: %2°").arg(step).arg(deg(d2, down))));
                down = d2;
                QPointF sp;
                QVERIFY(v->screenOf(pv, &sp));
                QVERIFY(QLineF(sp, QRectF(v->rect()).center()).length() < 1.5);
            }
        }
        QVERIFY(w.obliqueToolArmed());   // continua ativa para novos ajustes
        QCOMPARE(MeasurementStore::all().size(), 0);
        // botão direito encerra
        QTest::mouseClick(v, Qt::RightButton, {}, c);
        QTRY_VERIFY(!w.obliqueToolArmed());
        QVERIFY(!action->isChecked());
    }

    void customToolbar()
    {
        MainWindow w;
        const QStringList def = w.defaultToolbarItems();
        QVERIFY(def.contains(QStringLiteral("botao_layout")));
        QVERIFY(def.contains(QStringLiteral("ferramenta_distancia")));
        QCOMPARE(w.toolbarItems(), def);
        // catálogo: botões da barra e comandos dos menus
        const auto catalog = w.toolbarCatalog();
        auto has = [&](const QString& id) {
            return std::any_of(catalog.begin(), catalog.end(), [&](const ToolbarItem& c) { return c.id == id; });
        };
        QVERIFY(has(QStringLiteral("botao_janelas")) && has(QStringLiteral("sobre")) && has(QStringLiteral("plano_axial")));

        // diálogo: tirar, pôr, mover, separador
        ToolbarDialog dlg(catalog, w.toolbarItems(), def);
        QVERIFY(dlg.removeItem(QStringLiteral("botao_layout")));
        QVERIFY(!dlg.items().contains(QStringLiteral("botao_layout")));
        QVERIFY(dlg.addItem(QStringLiteral("plano_axial")));
        QVERIFY(!dlg.addItem(QStringLiteral("plano_axial")));   // repetido
        const int before = dlg.items().indexOf(QStringLiteral("plano_axial"));
        QVERIFY(dlg.moveItem(QStringLiteral("plano_axial"), -1));
        QCOMPARE(dlg.items().indexOf(QStringLiteral("plano_axial")), before - 1);
        dlg.addSeparator();
        QVERIFY(dlg.items().first().startsWith(QLatin1Char('#')));   // as abas vêm no diálogo
        QVERIFY(dlg.addTab(QStringLiteral("Minha aba")));
        QVERIFY(!dlg.addTab(QStringLiteral("Minha aba")));
        QVERIFY(dlg.addItem(QStringLiteral("sobre")));
        QVERIFY(dlg.renameTab(QStringLiteral("Minha aba"), QStringLiteral("Extras")));
        const QStringList custom = dlg.items();

        w.setToolbarItems(custom);
        QCOMPARE(w.toolbarItems(), custom);
        QAction* dist = w.commandAction(QStringLiteral("ferramenta_distancia"));
        QToolBar* bar = w.toolbarFor(dist);
        QVERIFY(bar);
        QVERIFY(dist && bar->widgetForAction(dist));
        QVERIFY(bar->widgetForAction(dist)->property("laudoTool").isValid());   // clique direito no ícone continua
        QVERIFY(w.toolbarPage(QStringLiteral("Extras")));
        QVERIFY(w.toolbarPage(QStringLiteral("Extras"))->actions().contains(w.commandAction(QStringLiteral("sobre"))));
        // gravado: nova janela abre com a barra personalizada
        {
            MainWindow w2;
            QCOMPARE(w2.toolbarItems(), custom);
        }
        // lista gravada antes das abas (sem "#"): vira uma aba, e a reconstrução ganha a dela
        w.setToolbarItems({QStringLiteral("ferramenta_distancia"), QStringLiteral("|"), QStringLiteral("ferramenta_zoom")});
        QCOMPARE(w.toolbarTabs()->count(), 2);
        QVERIFY(w.toolbarPage(QStringLiteral("Reconstrução")));
        // restaurar padrão (o botão com menu volta)
        w.setToolbarItems(def);
        QCOMPARE(w.toolbarItems(), def);
        QVERIFY(appSettings().toolbarItems.isEmpty());
        QVERIFY(w.findChild<QAction*>(QStringLiteral("personalizar_barra")));
    }

    void aboutBox()
    {
        MainWindow w;
        QAction* about = w.findChild<QAction*>(QStringLiteral("sobre"));
        QVERIFY(about);
        QCoreApplication::setApplicationVersion(QStringLiteral("9.8.7"));
        const QString text = MainWindow::aboutText();
        QVERIFY(text.contains(QStringLiteral("Versão:</b> 9.8.7")));
        QVERIFY(text.contains(QStringLiteral("Desenvolvedor:")));
        QVERIFY(text.contains(QStringLiteral("ANVISA")));
        QVERIFY(QRegularExpression(QStringLiteral("^\\d\\d/\\d\\d/\\d{4}$")).match(MainWindow::buildDate()).hasMatch());
        QVERIFY(text.contains(MainWindow::buildDate()));
        QCoreApplication::setApplicationVersion(QString());
    }

    void recentStudies()
    {
        recent::clear();
        QVERIFY(recent::load().isEmpty());
        recent::Entry a;
        a.paths = {QStringLiteral("/exames/a")};
        a.studyUid = QStringLiteral("1.1");
        a.patientName = QStringLiteral("PACIENTE A");
        recent::add(a);
        recent::Entry b = a;
        b.paths = {QStringLiteral("/exames/b")};
        b.studyUid = QStringLiteral("2.2");
        recent::add(b);
        QCOMPARE(recent::load().size(), 2);
        QCOMPARE(recent::load()[0].studyUid, QStringLiteral("2.2"));   // mais recente primeiro
        recent::add(a);   // reabrir o mesmo exame: sobe para o topo sem repetir
        QCOMPARE(recent::load().size(), 2);
        QCOMPARE(recent::load()[0].studyUid, QStringLiteral("1.1"));
        QVERIFY(recent::load()[0].openedAt.isValid());
        for (int i = 0; i < 20; ++i) {
            recent::Entry e;
            e.paths = {QStringLiteral("/x/%1").arg(i)};
            recent::add(e);
        }
        QCOMPARE(recent::load().size(), recent::kMaxEntries);
        recent::remove(0);
        QCOMPARE(recent::load()[0].paths, QStringList{QStringLiteral("/x/18")});
        QVERIFY(!recent::available(recent::load()[0]));
        // muitos arquivos: guarda a pasta comum
        const QString base = m_dir.filePath(QStringLiteral("biblioteca/PAC/estudo"));   // absoluto (com unidade no Windows)
        QStringList files;
        for (int i = 0; i < 30; ++i)
            files << base + QStringLiteral("/s%1/im%2.dcm").arg(i % 3).arg(i);
        QCOMPARE(recent::compactPaths(files), QStringList{base});
        QCOMPARE(recent::compactPaths(files.mid(0, 3)), files.mid(0, 3));
        recent::clear();
    }

    void welcomeScreen()
    {
        recent::clear();
        MainWindow w;
        w.resize(1100, 760);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QVERIFY(w.welcomeVisible());
        WelcomePage* page = w.welcomePage();
        QVERIFY(page && page->isVisible());
        for (const char* name : {"inicioPasta", "inicioCd", "inicioZip", "inicioBanco", "inicioPacs"})
            QVERIFY2(page->findChild<QToolButton*>(QLatin1String(name)), name);
        QVERIFY(page->findChild<QLabel*>(QStringLiteral("avisoInicial"))->text().contains(QStringLiteral("ANVISA")));
        QVERIFY(!page->recentList()->isVisible());   // lista vazia: mensagem no lugar
        QVERIFY(!w.activeViewport()->isVisible());

        // abrir um exame: a tela inicial dá lugar às imagens e o exame entra nos recentes
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        w.loadPaths({m_dir.path()});
        QVERIFY(loaded.wait(20000));
        QVERIFY(!w.welcomeVisible());
        QTRY_VERIFY(w.activeViewport()->isVisible());
        const auto list = recent::load();
        QCOMPARE(list.size(), 1);
        QCOMPARE(list[0].paths, QStringList{m_dir.path()});
        QCOMPARE(list[0].images, 55);
        QVERIFY(!list[0].studyUid.isEmpty());

        // Arquivo › Tela inicial: mostra os recentes e "Voltar ao exame"
        auto* home = w.findChild<QAction*>(QStringLiteral("tela_inicial"));
        QVERIFY(home);
        home->trigger();
        QVERIFY(w.welcomeVisible());
        QCOMPARE(page->recentList()->topLevelItemCount(), 1);
        QCOMPARE(page->recentList()->topLevelItem(0)->text(4), QStringLiteral("55"));
        auto* back = page->findChild<QPushButton*>(QStringLiteral("voltarExame"));
        QVERIFY(back && back->isVisible());
        back->click();
        QVERIFY(!w.welcomeVisible());
        // reabrir pelo recente: pede para carregar os mesmos caminhos
        w.showWelcome(true);
        QSignalSpy reopen(page, &WelcomePage::openRecentRequested);
        emit page->recentList()->itemActivated(page->recentList()->topLevelItem(0), 0);
        QCOMPARE(reopen.size(), 1);
        QCOMPARE(reopen[0][0].toStringList(), QStringList{m_dir.path()});
        QVERIFY(loaded.wait(20000));
        QVERIFY(!w.welcomeVisible());
        // dados do paciente ocultos também na lista
        appSettings().hidePatientData = true;
        page->refresh();
        QCOMPARE(page->recentList()->topLevelItem(0)->text(0), QStringLiteral("(dados ocultos)"));
        appSettings().hidePatientData = false;
        recent::clear();
    }

    void keyImages()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        KeyImageStore::instance().clear();
        KeyImagePanel* panel = w.keyImagePanel();
        QVERIFY(panel && panel->isVisible());
        auto* action = w.findChild<QAction*>(QStringLiteral("imagem_chave"));
        QVERIFY(action);
        QCOMPARE(action->shortcut(), QKeySequence(QStringLiteral("Ctrl+K")));
        action->trigger();
        const int first = v->index();
        v->setIndex(first + 1);
        QTRY_COMPARE(v->index(), first + 1);
        QVERIFY(w.addKeyImage());
        const auto& all = KeyImageStore::instance().all();
        QCOMPARE(all.size(), 2);
        QCOMPARE(panel->list()->count(), 2);
        QCOMPARE(all[0].image.size(), v->size() * v->devicePixelRatio());
        QVERIFY(all[0].context.startsWith(QStringLiteral("S")) && all[0].context.contains(QStringLiteral("Im %1").arg(first + 1)));
        QVERIFY(!all[0].imageKey.isEmpty() && all[0].imageKey != all[1].imageKey);

        // copiar: uma selecionada vai como está; nenhuma selecionada = todas numa grade com legenda
        panel->list()->item(0)->setSelected(true);
        panel->copySelected();
        QCOMPARE(QApplication::clipboard()->image().size(), all[0].image.size());
        panel->list()->clearSelection();
        panel->copySelected();
        const QImage grid = QApplication::clipboard()->image();
        QVERIFY(grid.width() > all[0].image.width());
        // arrastar para fora leva a imagem
        std::unique_ptr<QMimeData> mime(panel->list()->model()->mimeData({panel->list()->model()->index(1, 0)}));
        QVERIFY(mime && mime->hasImage());

        // duplo clique volta à imagem marcada
        v->setIndex(first + 3);
        QTRY_COMPARE(v->index(), first + 3);
        emit panel->list()->itemDoubleClicked(panel->list()->item(0));
        QTRY_COMPARE(v->index(), first);

        // apagar
        panel->list()->item(1)->setSelected(true);
        QTest::keyClick(panel, Qt::Key_Delete);
        QCOMPARE(KeyImageStore::instance().all().size(), 1);
        QCOMPARE(panel->list()->count(), 1);
        KeyImageStore::instance().clear();
    }

    void polygonsAndCursors()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        MeasurementStore::clearAll();
        auto at = [&](double x, double y) { return v->imageToScreen().map(QPointF(x, y)).toPoint(); };
        // cursor com a figura da ferramenta (bitmap), diferente para cada ferramenta
        w.setTool(Tool::WindowLevel);
        QCOMPARE(v->cursor().shape(), Qt::BitmapCursor);
        const qint64 wl = v->cursor().pixmap().cacheKey();
        w.setTool(Tool::Polygon);
        QCOMPARE(v->cursor().shape(), Qt::BitmapCursor);
        QVERIFY(v->cursor().pixmap().cacheKey() != wl);
        QCOMPARE(v->cursor().hotSpot(), QPoint(7, 7));

        // polígono fechado: 4 cliques e clique no 1º ponto (quadrado de 10 × 10 px = 5 × 5 mm)
        for (const QPointF& q : {QPointF(10, 10), QPointF(20, 10), QPointF(20, 20), QPointF(10, 20)}) {
            QTest::mouseClick(v, Qt::LeftButton, {}, at(q.x(), q.y()));
            QTest::qWait(300);   // sem virar duplo clique
        }
        QCOMPARE(MeasurementStore::all().size(), 0);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(10, 10));
        QCOMPARE(MeasurementStore::all().size(), 1);
        Measurement m = MeasurementStore::all().last();
        QCOMPARE(m.type, Tool::Polygon);
        QCOMPARE(m.pts.size(), 4);
        QVERIFY2(m.summary.join(QLatin1Char(' ')).contains(QStringLiteral("Área: 0,28 cm²")), qPrintable(m.summary.join(QLatin1Char('|'))));
        QVERIFY2(m.summary.join(QLatin1Char(' ')).contains(QRegularExpression(QStringLiteral("Perímetro: (20,[0-3]) mm"))),
                 qPrintable(m.summary.join(QLatin1Char('|'))));
        QVERIFY(m.summary.join(QLatin1Char(' ')).contains(QStringLiteral("Média:")));

        // polígono fechado terminado com duplo clique (triângulo)
        QTest::qWait(300);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(40, 10));
        QTest::qWait(300);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(60, 10));
        QTest::qWait(300);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(60, 30));
        QTest::mouseDClick(v, Qt::LeftButton, {}, at(60, 30));
        QCOMPARE(MeasurementStore::all().size(), 2);
        QCOMPARE(MeasurementStore::all().last().pts.size(), 3);
        QVERIFY(MeasurementStore::all().last().summary.join(QLatin1Char(' ')).contains(QStringLiteral("Área: 0,59 cm²")));
        QVERIFY(!w.isMaximizedViewport());   // o duplo clique terminou o polígono, não maximizou

        // polígono aberto terminado com Enter: 15 + 20 mm
        QTest::qWait(300);
        w.setTool(Tool::Polyline);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(10, 50));
        QTest::qWait(300);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(40, 50));
        QTest::qWait(300);
        QTest::mouseClick(v, Qt::LeftButton, {}, at(40, 90));
        QTest::keyClick(v, Qt::Key_Return);
        QCOMPARE(MeasurementStore::all().size(), 3);
        m = MeasurementStore::all().last();
        QCOMPARE(m.type, Tool::Polyline);
        // a curva arredonda o canto: perto de 15 + 20 mm, igual ao comprimento da linha desenhada
        {
            const double len = measure::pathLengthMm(measure::smoothPath(m.pts, false), false, *v->currentImage());
            QVERIFY2(len > 34 && len < 36, qPrintable(QString::number(len)));
            QVERIFY2(m.summary.join(QLatin1Char(' ')).contains(QStringLiteral("Comprimento: ") +
                                                                QLocale(QLocale::Portuguese, QLocale::Brazil).toString(len, 'f', 1)),
                     qPrintable(m.summary.join(QLatin1Char('|'))));
            // passa pelos pontos clicados
            const auto path = measure::smoothPath(m.pts, false);
            QCOMPARE(path.first(), m.pts.first());
            QCOMPARE(path.last(), m.pts.last());
            QVERIFY(std::any_of(path.begin(), path.end(), [&](const QPointF& q) { return QLineF(q, m.pts[1]).length() < 1e-9; }));
        }
        MeasurementStore::clearAll();
        w.setTool(Tool::WindowLevel);
    }

    void progressiveLoading()
    {
        MainWindow::setPartialInterval(0);   // uma parte a cada arquivo (a interface descarta as que se acumulam)
        MainWindow w;
        w.resize(1000, 700);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QSignalSpy partial(&w, &MainWindow::partialLoaded);
        QSignalSpy loaded(&w, &MainWindow::loadFinished);
        int imagesAtFirstPartial = -1;
        connect(&w, &MainWindow::partialLoaded, this, [&]() {
            if (imagesAtFirstPartial < 0 && w.activeViewport()->series())
                imagesAtFirstPartial = w.activeViewport()->imageCount();
        });
        w.loadPaths({m_dir.path()});
        QVERIFY(loaded.wait(20000));
        MainWindow::setPartialInterval(400);
        QVERIFY(partial.count() >= 1);
        QVERIFY2(imagesAtFirstPartial > 0 && imagesAtFirstPartial < 40, qPrintable(QString::number(imagesAtFirstPartial)));
        Viewport* v = w.activeViewport();
        QTRY_VERIFY(v->currentImage());
        QCOMPARE(v->imageCount(), 40);   // série completa no fim, no mesmo quadro
        int listed = -1;
        for (int i = 0; i < w.seriesBrowser()->topLevelItemCount(); ++i)
            for (int j = 0; j < w.seriesBrowser()->topLevelItem(i)->childCount(); ++j) {
                QTreeWidgetItem* it = w.seriesBrowser()->topLevelItem(i)->child(j);
                if (it->data(0, Qt::UserRole).toString() == v->series()->seriesUid)
                    listed = it->data(0, Qt::UserRole + 1).toInt();
            }
        QCOMPARE(listed, 40);   // número de imagens atualizado na lista
        QTRY_VERIFY(!w.findChild<QWidget*>(QStringLiteral("progressoLeitura")));   // barra de progresso some
    }

    void secondWindow()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QCOMPARE(MainWindow::windows().size(), 1);
        MainWindow* w2 = w.openNewWindow();
        QVERIFY(w2 && w2->isSecondary());
        QCOMPARE(MainWindow::windows().size(), 2);
        QVERIFY(QTest::qWaitForWindowExposed(w2));
        Viewport* v2 = w2->activeViewport();
        QTRY_VERIFY(v2->currentImage());
        QCOMPARE(v2->series()->seriesUid, v->series()->seriesUid);   // estudo de uma série só
        // Rolagem sincronizada entre as janelas
        w.setSync(true);
        v->setIndex(5);
        QCOMPARE(v2->index(), 5);
        v2->setIndex(30);
        QCOMPARE(v->index(), 30);
        // Zoom sincronizado (botão direito = zoom)
        w.setSyncZoom(true);
        QVERIFY(w2->findChildren<QAction*>().size() > 0);
        const double z0 = v2->zoom();
        const QPoint c = v->rect().center();
        QTest::mousePress(v, Qt::RightButton, Qt::NoModifier, c);
        QTest::mouseMove(v, c - QPoint(0, 60));
        QTest::mouseRelease(v, Qt::RightButton, Qt::NoModifier, c - QPoint(0, 60));
        QVERIFY(v->zoom() > z0 * 1.2);
        QCOMPARE(v2->zoom(), v->zoom());
        // Desligar numa janela desliga nas outras
        w2->setSync(false);
        v->setIndex(10);
        QCOMPARE(v2->index(), 30);
        w.setSync(true);
        w.setSyncZoom(false);
        // Fechar a extra: some da lista e a rolagem segue funcionando
        w2->close();
        QTRY_COMPARE(MainWindow::windows().size(), 1);
        v->setIndex(12);
        QCOMPARE(v->index(), 12);
    }

    void iconsRender()
    {
        const QStringList names = icons::names();
        QVERIFY(names.contains(QStringLiteral("scroll")));
        QVERIFY(names.size() >= 26);
        for (const QString& n : names) {
            const QImage img = icons::get(n).pixmap(QSize(32, 32)).toImage();
            int drawn = 0;
            for (int y = 0; y < img.height(); ++y)
                for (int x = 0; x < img.width(); ++x)
                    drawn += qAlpha(img.pixel(x, y)) > 0;
            QVERIFY2(drawn > 20, qPrintable(n));   // desenhou alguma coisa
        }
        QVERIFY(icons::get(QStringLiteral("nao-existe")).pixmap(QSize(16, 16)).toImage().pixel(8, 8) == 0);
    }

    void defaultKeysAndIcons()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        v->setFocus();
        QTest::keyClick(v, Qt::Key_R);
        QCOMPARE(w.buttonTool(Qt::LeftButton), Tool::Scroll);
        QTest::keyClick(v, Qt::Key_D);
        QCOMPARE(w.buttonTool(Qt::LeftButton), Tool::Length);
        v->rotate(90);
        QTest::keyClick(v, Qt::Key_R, Qt::ShiftModifier);   // restaurar visualização
        QCOMPARE(w.buttonTool(Qt::LeftButton), Tool::Length);
        QCOMPARE(v->rotation(), 0);
        // menus de Visualizar e medidas guiadas com ícone
        for (const char* id : {"visualizar_girar_90_horario", "visualizar_espelhar_horizontal_h", "visualizar_restaurar_visualizacao_r",
                               "visualizar_sincronizar_janela_nivel", "fechar_exame", "guiada_tagt", "guiada_costelas", "visualizar_layout_2_2"}) {
            QAction* a = w.commandAction(QString::fromLatin1(id));
            QVERIFY2(a && !a->icon().isNull(), id);
        }
        QVERIFY(!w.commandAction(QStringLiteral("visualizar_layout_2_2"))->icon().pixmap(24, 24).isNull());
        int missing = 0;
        QStringList names;
        for (const auto& c : w.toolbarCatalog())
            if (c.icon.isNull() && !c.text.endsWith(QStringLiteral("› ")))
                ++missing, names << c.id;
        QVERIFY2(missing == 0, qPrintable(names.join(", ")));
        // a barra padrão segue a organização pedida
        QToolBar* inicio = w.toolbarPage(QStringLiteral("Início"));
        QVERIFY(inicio && inicio->actions().contains(w.commandAction(QStringLiteral("visualizar_girar_90_horario"))));
        QVERIFY(w.toolbarPage(QStringLiteral("Avançadas")));
    }

    void panelToggles()
    {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QAction* bar = w.findChild<QAction*>(QStringLiteral("mostrar_barra"));
        QAction* series = w.findChild<QAction*>(QStringLiteral("mostrar_series"));
        QAction* meas = w.findChild<QAction*>(QStringLiteral("mostrar_medidas"));
        QVERIFY(bar && series && meas);
        QCOMPARE(bar->shortcut(), QKeySequence(Qt::Key_F8));
        QCOMPARE(series->shortcut(), QKeySequence(Qt::Key_F9));
        QVERIFY(w.toolbarHost()->isVisible() && bar->isChecked());
        bar->trigger();
        QVERIFY(!w.toolbarHost()->isVisible());
        QVERIFY(!bar->isChecked());
        bar->trigger();
        QVERIFY(w.toolbarHost()->isVisible());
        auto* dock = w.findChild<QDockWidget*>(QStringLiteral("seriesDock"));
        QVERIFY(dock && dock->isVisible() && series->isChecked());
        series->trigger();
        QVERIFY(!dock->isVisible());
        series->trigger();
        QVERIFY(dock->isVisible());
        // também no menu Janela da barra superior
        QMenu* janela = nullptr;
        for (QAction* a : w.menuBar()->actions())
            if (a->menu() && a->text().remove(QLatin1Char('&')) == QLatin1String("Janela"))
                janela = a->menu();
        QVERIFY(janela);
        QVERIFY(janela->actions().contains(bar) && janela->actions().contains(series) && janela->actions().contains(meas));
        // atalho do botão funciona com a aba dele escondida
        QVERIFY(w.showToolbarTab(QStringLiteral("Início")));
        QAction* dist = w.commandAction(QStringLiteral("ferramenta_distancia"));
        QVERIFY(w.actions().contains(dist));
    }

    void toolbarIcons()
    {
        MainWindow w;
        QTabWidget* tabs = w.toolbarTabs();
        QVERIFY(tabs);
        QStringList names;
        for (int i = 0; i < tabs->count(); ++i)
            names << tabs->tabText(i);
        QCOMPARE(names, QStringList({QStringLiteral("Início"), QStringLiteral("Medidas"), QStringLiteral("Avançadas"),
                                     QStringLiteral("Reconstrução")}));
        int buttons = 0;
        for (int i = 0; i < tabs->count(); ++i) {
            auto* tb = qobject_cast<QToolBar*>(tabs->widget(i));
            QVERIFY(tb);
            QCOMPARE(tb->toolButtonStyle(), Qt::ToolButtonIconOnly);
            for (QAction* a : tb->actions()) {
                if (a->isSeparator() || a->objectName() == QLatin1String("controles_reconstrucao"))
                    continue;
                // Inclui os botões com menu (layout, janelas, medidas guiadas)
                auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(a));
                QVERIFY2(b && !b->icon().isNull(), qPrintable(a->text()));
                QVERIFY2(!b->toolTip().isEmpty(), qPrintable(a->text()));
                ++buttons;
            }
        }
        QVERIFY(buttons >= 25);
        // Dica com o nome completo e o atalho
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->toolTip(), QStringLiteral("Rolar imagens (R)"));
    }

    void scrollTool()
    {
        MainWindow w;
        Viewport* v = open(w);
        QVERIFY(v);
        QAction* rolar = w.commandAction(QStringLiteral("ferramenta_rolar"));
        QVERIFY(rolar);
        rolar->trigger();
        QVERIFY(rolar->isChecked());
        const int start = v->index();
        const QPoint c = v->rect().center();
        // Arrastar 100 px para baixo avança (40 cortes numa tela de ~600 px: ~15 px por corte)
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, c);
        for (int dy = 10; dy <= 100; dy += 10)
            QTest::mouseMove(v, c + QPoint(0, dy));
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, c + QPoint(0, 100));
        const int after = v->index();
        QVERIFY2(after > start + 3, qPrintable(QStringLiteral("%1 → %2").arg(start).arg(after)));
        // Para cima volta
        QTest::mousePress(v, Qt::LeftButton, Qt::NoModifier, c);
        for (int dy = 10; dy <= 60; dy += 10)
            QTest::mouseMove(v, c - QPoint(0, dy));
        QTest::mouseRelease(v, Qt::LeftButton, Qt::NoModifier, c - QPoint(0, 60));
        QVERIFY(v->index() < after);
        // Não mede nada nem muda a janela
        QCOMPARE(v->windowCenter(), v->currentImage()->hasWindow ? v->currentImage()->windowCenter : v->currentImage()->autoCenter);
    }

    void customShortcuts()
    {
        MainWindow w;
        const auto entries = w.shortcutEntries();
        QVERIFY(entries.size() > 40);
        auto find = [&](const QString& id) {
            for (const ShortcutEntry& e : entries)
                if (e.id == id)
                    return e;
            return ShortcutEntry{};
        };
        QCOMPARE(find(QStringLiteral("ferramenta_rolar")).defaultKey, QKeySequence(QStringLiteral("R")));
        QCOMPARE(find(QStringLiteral("ferramenta_distancia")).defaultKey, QKeySequence(QStringLiteral("D")));
        QCOMPARE(find(QStringLiteral("ferramenta_seta")).defaultKey, QKeySequence(QStringLiteral("S")));
        // Ids únicos (são as chaves gravadas)
        QSet<QString> ids;
        for (const ShortcutEntry& e : entries) {
            QVERIFY2(!ids.contains(e.id), qPrintable(e.id));
            ids.insert(e.id);
        }
        QVERIFY(ids.contains(QStringLiteral("arquivo_abrir_arquivos")));

        // Diálogo: repetir uma tecla é recusado; trocar funciona
        ShortcutDialog dlg(entries);
        QVERIFY(dlg.conflicts().isEmpty());
        QVERIFY(dlg.setKey(QStringLiteral("ferramenta_rolar"), QKeySequence(QStringLiteral("S"))));
        QCOMPARE(dlg.conflicts().size(), 1);
        QVERIFY(dlg.conflicts()[0].contains(QStringLiteral("Seta")));
        QVERIFY(dlg.setKey(QStringLiteral("ferramenta_rolar"), QKeySequence(QStringLiteral("Ctrl+Alt+Y"))));
        QVERIFY(dlg.setKey(QStringLiteral("ferramenta_seta"), QKeySequence()));   // sem atalho
        QVERIFY(dlg.conflicts().isEmpty());
        const auto over = dlg.overrides();
        QCOMPARE(int(over.size()), 2);
        QCOMPARE(over.at(QStringLiteral("ferramenta_rolar")), QStringLiteral("Ctrl+Alt+Y"));
        QCOMPARE(over.at(QStringLiteral("ferramenta_seta")), QString());

        w.applyShortcutOverrides(over);
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+Y")));
        QVERIFY(w.commandAction(QStringLiteral("ferramenta_seta"))->shortcut().isEmpty());
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->toolTip(), QStringLiteral("Rolar imagens (Ctrl+Alt+Y)"));

        // Gravado: uma nova janela já abre com os atalhos trocados
        QCOMPARE(AppSettings::load().shortcuts.at(QStringLiteral("ferramenta_rolar")), QStringLiteral("Ctrl+Alt+Y"));
        MainWindow w2;
        QCOMPARE(w2.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("Ctrl+Alt+Y")));

        // A tecla nova ativa a ferramenta
        w2.resize(800, 600);
        w2.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w2));
        w2.activateWindow();
        if (QTest::qWaitForWindowActive(&w2)) {
            QTest::keyClick(&w2, Qt::Key_Y, Qt::ControlModifier | Qt::AltModifier);
            QTRY_VERIFY(w2.commandAction(QStringLiteral("ferramenta_rolar"))->isChecked());
        }

        // Restaurar padrões
        ShortcutDialog dlg2(w2.shortcutEntries());
        dlg2.restoreDefaults();
        QVERIFY(dlg2.overrides().empty());
        w2.applyShortcutOverrides(dlg2.overrides());
        QCOMPARE(w2.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("R")));
        QVERIFY(AppSettings::load().shortcuts.empty());
    }
};

QTEST_MAIN(InterfaceTest)
#include "interface_test.moc"
