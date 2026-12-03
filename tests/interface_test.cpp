// Testes da interface: ícones da barra, ferramenta Rolar e atalhos personalizáveis.
#include <QKeySequenceEdit>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QtTest>

#include "TestDicom.h"
#include "core/Settings.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"
#include "ui/ShortcutDialog.h"
#include "ui/Viewport.h"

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
            QVERIFY(writeTestImage(m_dir.filePath(QStringLiteral("%1.dcm").arg(i)), t));
        }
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

    void toolbarIcons()
    {
        MainWindow w;
        QToolBar* tb = w.toolbar();
        QVERIFY(tb);
        QCOMPARE(tb->toolButtonStyle(), Qt::ToolButtonIconOnly);
        int buttons = 0;
        for (QAction* a : tb->actions()) {
            if (a->isSeparator())
                continue;
            // Inclui os botões com menu (layout, janelas)
            auto* b = qobject_cast<QToolButton*>(tb->widgetForAction(a));
            QVERIFY2(b && !b->icon().isNull(), qPrintable(a->text()));
            QVERIFY2(!b->toolTip().isEmpty(), qPrintable(a->text()));
            ++buttons;
        }
        QVERIFY(buttons >= 25);
        // Dica com o nome completo e o atalho
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->toolTip(), QStringLiteral("Rolar imagens (G)"));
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
        QCOMPARE(find(QStringLiteral("ferramenta_rolar")).defaultKey, QKeySequence(QStringLiteral("G")));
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
        QVERIFY(dlg.setKey(QStringLiteral("ferramenta_rolar"), QKeySequence(QStringLiteral("Y"))));
        QVERIFY(dlg.setKey(QStringLiteral("ferramenta_seta"), QKeySequence()));   // sem atalho
        QVERIFY(dlg.conflicts().isEmpty());
        const auto over = dlg.overrides();
        QCOMPARE(int(over.size()), 2);
        QCOMPARE(over.at(QStringLiteral("ferramenta_rolar")), QStringLiteral("Y"));
        QCOMPARE(over.at(QStringLiteral("ferramenta_seta")), QString());

        w.applyShortcutOverrides(over);
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("Y")));
        QVERIFY(w.commandAction(QStringLiteral("ferramenta_seta"))->shortcut().isEmpty());
        QCOMPARE(w.commandAction(QStringLiteral("ferramenta_rolar"))->toolTip(), QStringLiteral("Rolar imagens (Y)"));

        // Gravado: uma nova janela já abre com os atalhos trocados
        QCOMPARE(AppSettings::load().shortcuts.at(QStringLiteral("ferramenta_rolar")), QStringLiteral("Y"));
        MainWindow w2;
        QCOMPARE(w2.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("Y")));

        // A tecla nova ativa a ferramenta
        w2.resize(800, 600);
        w2.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w2));
        w2.activateWindow();
        if (QTest::qWaitForWindowActive(&w2)) {
            QTest::keyClick(&w2, Qt::Key_Y);
            QTRY_VERIFY(w2.commandAction(QStringLiteral("ferramenta_rolar"))->isChecked());
        }

        // Restaurar padrões
        ShortcutDialog dlg2(w2.shortcutEntries());
        dlg2.restoreDefaults();
        QVERIFY(dlg2.overrides().empty());
        w2.applyShortcutOverrides(dlg2.overrides());
        QCOMPARE(w2.commandAction(QStringLiteral("ferramenta_rolar"))->shortcut(), QKeySequence(QStringLiteral("G")));
        QVERIFY(AppSettings::load().shortcuts.empty());
    }
};

QTEST_MAIN(InterfaceTest)
#include "interface_test.moc"
