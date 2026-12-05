#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>
#include <QTimer>

#include "app/CrashLog.h"
#include "core/Session.h"
#include "core/DicomUtils.h"
#include "core/License.h"
#include "core/Settings.h"
#include "ui/LicenseDialog.h"
#include "ui/MainWindow.h"
#include <QMessageBox>
#include "ui/Volume3DWindow.h"
#include <QComboBox>
#include "ui/StudyBrowser.h"
#include "ui/Viewport.h"

static void applyDarkTheme(QApplication& app)
{
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette p;
    p.setColor(QPalette::Window, QColor(37, 37, 38));
    p.setColor(QPalette::WindowText, QColor(220, 220, 220));
    p.setColor(QPalette::Base, QColor(25, 25, 26));
    p.setColor(QPalette::AlternateBase, QColor(45, 45, 48));
    p.setColor(QPalette::ToolTipBase, QColor(50, 50, 50));
    p.setColor(QPalette::ToolTipText, QColor(230, 230, 230));
    p.setColor(QPalette::Text, QColor(220, 220, 220));
    p.setColor(QPalette::Button, QColor(45, 45, 48));
    p.setColor(QPalette::ButtonText, QColor(220, 220, 220));
    p.setColor(QPalette::Highlight, QColor(255, 140, 0));
    p.setColor(QPalette::HighlightedText, Qt::black);
    p.setColor(QPalette::PlaceholderText, QColor(130, 130, 130));
    p.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 120, 120));
    p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120, 120, 120));
    app.setPalette(p);
}

// Se o DCMTK foi compilado com dicionário externo, usa o dicom.dic ao lado do executável.
static void configureDicomDictionary()
{
    if (!qEnvironmentVariableIsEmpty("DCMDICTPATH"))
        return;
    const QString dic = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("dicom.dic"));
    if (QFileInfo::exists(dic))
        qputenv("DCMDICTPATH", QDir::toNativeSeparators(dic).toLocal8Bit());
}

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    configureDicomDictionary();
    QApplication::setOrganizationName(QStringLiteral("LaudoViewer"));
    QApplication::setApplicationName(QStringLiteral("LaudoViewer"));
    QApplication::setApplicationVersion(QStringLiteral(LV_VERSION));   // versão do CMakeLists.txt
    QApplication::setWindowIcon(QIcon(QStringLiteral(":/laudoviewer.png")));
    logging::install();
    logging::step("tema");
    applyDarkTheme(app);
    logging::step("codecs DICOM");
    dicomutil::registerCodecs();

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Visualizador DICOM para laudo"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("caminhos"), QStringLiteral("Pastas ou arquivos DICOM para abrir"));
    QCommandLineOption layoutOpt(QStringLiteral("layout"), QStringLiteral("Layout inicial, ex.: 2x2"), QStringLiteral("RxC"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Salva captura da janela e sai (testes)"), QStringLiteral("arquivo"));
    QCommandLineOption sizeOpt(QStringLiteral("size"), QStringLiteral("Tamanho da janela, ex.: 1600x1000"), QStringLiteral("WxH"));
    QCommandLineOption compareOpt(QStringLiteral("compare"), QStringLiteral("Após abrir, compara com o exame anterior"));
    QCommandLineOption pageOpt(QStringLiteral("page"), QStringLiteral("Página do protocolo a exibir (1, 2...)"), QStringLiteral("n"));
    QCommandLineOption libOpt(QStringLiteral("biblioteca"), QStringLiteral("Pasta do banco de exames nesta execução"), QStringLiteral("pasta"));
    QCommandLineOption dbOpt(QStringLiteral("banco"), QStringLiteral("Abre a janela Banco de exames"));
    QCommandLineOption importOpt(QStringLiteral("importar"), QStringLiteral("Importa os caminhos para o banco em vez de só abrir"));
    QCommandLineOption mprOpt(QStringLiteral("mpr"), QStringLiteral("Após abrir, mostra o MPR (axial, coronal, sagital)"));
    QCommandLineOption slabOpt(QStringLiteral("mip"), QStringLiteral("Após o MPR, MIP com esta espessura no coronal (mm)"), QStringLiteral("mm"));
    QCommandLineOption noDbOpt(QStringLiteral("sem-banco"), QStringLiteral("Não usa o banco de exames (visualizador de CD)"));
    QCommandLineOption vrOpt(QStringLiteral("3d"), QStringLiteral("Após abrir, mostra o volume 3D com este preset (ex.: Ossos)"),
                             QStringLiteral("preset"));
    QCommandLineOption quitOpt(QStringLiteral("teste-inicio"),
                               QStringLiteral("Abre a janela e fecha sozinho após n ms (teste de inicialização)"),
                               QStringLiteral("ms"));
    QCommandLineOption resetOpt(QStringLiteral("redefinir-janela"),
                                QStringLiteral("Esquece a posição das barras e da janela gravadas (se não abrir)"));
    QCommandLineOption viewOpt(QStringLiteral("vista"), QStringLiteral("Vista do 3D: A, P, D, E, S ou I"), QStringLiteral("letra"));
    QCommandLineOption activateOpt(QStringLiteral("ativar"),
                                   QStringLiteral("Ativa a chave de licença e sai (código 0 = ativada; usado pelo instalador)"),
                                   QStringLiteral("chave"));
    QCommandLineOption acceptOpt(QStringLiteral("aceitar-aviso"),
                                 QStringLiteral("Registra que o aviso de uso não médico foi aceito (no instalador) e sai"));
    parser.addOptions({layoutOpt, shotOpt, sizeOpt, compareOpt, pageOpt, libOpt, dbOpt, importOpt, noDbOpt, mprOpt, slabOpt,
                       vrOpt, viewOpt, quitOpt, resetOpt, activateOpt, acceptOpt});
    parser.process(app);

    // --- licença e aviso de uso não médico ---
    if (parser.isSet(activateOpt) || parser.isSet(acceptOpt)) {
        logging::startupFinished();   // não é uma abertura da janela
        if (parser.isSet(acceptOpt))
            license::setNoticeAccepted(true);
        if (!parser.isSet(activateOpt))
            return 0;
        const QString key = parser.value(activateOpt);
        const license::Check c = license::verify(key, license::productionPublicKey(), QDate::currentDate(),
                                                 license::machineId(), license::lastSeen());
        if (c.ok()) {
            license::store(key);
            license::touch(QDate::currentDate());
        }
        switch (c.status) {
        case license::Status::Valid: return 0;
        case license::Status::BadSignature: return 2;
        case license::Status::Expired: return 3;
        case license::Status::OtherMachine: return 4;
        case license::Status::ClockBack: return 5;
        default: return 1;
        }
    }
    // o teste de inicialização do CI (fecha sozinho em poucos segundos) roda sem licença
    const bool startupTest = parser.isSet(quitOpt) && parser.value(quitOpt).toInt() > 0 &&
                             parser.value(quitOpt).toInt() <= 20000;
    auto ensureLicense = []() {
        const license::Check c = license::current();
        if (c.ok() && license::noticeAccepted())
            return true;
        LicenseDialog dlg(LicenseDialog::Mode::Required);
        return dlg.exec() == QDialog::Accepted;
    };
    if (!startupTest) {
        logging::step("licença");
        if (!ensureLicense()) {
            logging::startupFinished();   // "Sair" na ativação não é falha de inicialização
            return 1;
        }
        license::touch(QDate::currentDate());
    }
    if (parser.isSet(noDbOpt))
        appSettings().databaseEnabled = false;
    if (parser.isSet(libOpt))
        appSettings().libraryDir = parser.value(libOpt); // não é gravado nas preferências

    // se a última abertura não chegou à janela pronta, recomeça sem o estado gravado das barras e da janela
    if (parser.isSet(resetOpt) || logging::previousStartFailed()) {
        qWarning("Inicialização anterior não terminou: posição da janela e das barras redefinida.");
        MainWindow::forgetWindowState();
    }
    logging::step("janela principal");
    MainWindow w;
    if (parser.isSet(sizeOpt)) {
        const QStringList s = parser.value(sizeOpt).split(QLatin1Char('x'));
        if (s.size() == 2)
            w.resize(s[0].toInt(), s[1].toInt());
    }
    if (parser.isSet(layoutOpt)) {
        const QStringList s = parser.value(layoutOpt).split(QLatin1Char('x'));
        if (s.size() == 2)
            w.setLayoutGrid(s[0].toInt(), s[1].toInt());
    }
    logging::step("mostrar janela");
    w.show();
    if (parser.isSet(quitOpt))
        QTimer::singleShot(parser.value(quitOpt).toInt(), &app, []() { QApplication::quit(); });
    if (!startupTest) {
        // aviso de vencimento próximo
        const license::Check c = license::current();
        if (c.ok() && c.daysLeft <= 15 && !parser.isSet(shotOpt))
            QTimer::singleShot(1200, &w, [&w, c]() {
                QMessageBox::information(&w, QStringLiteral("Licença"),
                                         QStringLiteral("%1\nPeça a renovação ao autor e ative a nova chave em Ajuda › "
                                                        "Licença.").arg(c.message()));
            });
        // com o programa aberto por dias, confere de hora em hora (vencimento à meia-noite)
        auto* timer = new QTimer(&w);
        timer->setInterval(60 * 60 * 1000);
        QObject::connect(timer, &QTimer::timeout, &w, [ensureLicense]() {
            if (license::current().ok())
                return license::touch(QDate::currentDate());
            if (!ensureLicense())
                QApplication::quit();
        });
        timer->start();
    }
    QTimer::singleShot(1500, &app, []() {
        logging::step("em uso");
        logging::startupFinished();
    });

    const bool compare = parser.isSet(compareOpt);
    const int page = parser.value(pageOpt).toInt();
    const bool openMpr = parser.isSet(mprOpt);
    const double mip = parser.value(slabOpt).toDouble();
    if (openMpr && mip > 0)
        QObject::connect(&w, &MainWindow::mprReady, &w, [&w, mip](bool ok) {
            static bool done = false;
            const auto vps = w.visibleViewports();
            if (!ok || done || vps.size() < 2)
                return;
            done = true;
            vps[1]->setFocus();
            QMetaObject::invokeMethod(&w, [&w, mip, vps]() {
                emit vps[1]->activated(vps[1]);
                w.setSlab(1, mip);
            }, Qt::QueuedConnection);
        });
    const bool open3d = parser.isSet(vrOpt);
    if (open3d) {
        const QString presetName = parser.value(vrOpt), view = parser.value(viewOpt).toUpper(), shot = parser.value(shotOpt);
        QObject::connect(&w, &MainWindow::volume3DReady, &w, [presetName, view, shot](Volume3DWindow* win) {
            if (!win)
                return;
            for (int i = 0; i < int(vr::presets().size()); ++i)
                if (vr::presets()[size_t(i)].name.startsWith(presetName, Qt::CaseInsensitive))
                    win->presetBox()->setCurrentIndex(i);
            const QString views = QStringLiteral("APDESI");
            if (!view.isEmpty() && views.contains(view.left(1)))
                win->canvas()->setView(vr::View(views.indexOf(view.left(1))));
            if (!shot.isEmpty())
                QTimer::singleShot(800, win, [win, shot]() {
                    win->grab().save(shot);
                    QApplication::quit();
                });
        });
    }
    QObject::connect(&w, &MainWindow::loadFinished, &w, [&w, compare, page, openMpr, open3d]() {
        if (open3d)
            QTimer::singleShot(0, &w, [&w]() { w.open3D(); });
        if (compare)
            w.compareWithPrior();
        if (page > 0)
            w.showPage(page - 1);
        if (openMpr)
            w.openMpr();
    });

    const QStringList paths = parser.positionalArguments();
    const bool importing = parser.isSet(importOpt) && !paths.isEmpty();
    if (parser.isSet(dbOpt) || importing) {
        const QString shot = parser.value(shotOpt);
        QTimer::singleShot(0, &w, [&w, paths, importing, shot]() {
            StudyBrowser* b = w.openStudyBrowser(0);
            if (!b)
                return;
            auto grabAndQuit = [b, shot]() {
                if (shot.isEmpty())
                    return;
                QTimer::singleShot(1000, b, [b, shot]() {
                    b->grab().save(shot);
                    QApplication::quit();
                });
            };
            if (importing) {
                QObject::connect(b, &StudyBrowser::importFinished, b, grabAndQuit);
                b->importPaths(paths, appSettings().importCopy);
            } else {
                grabAndQuit();
            }
        });
    } else if (parser.isSet(shotOpt) && !open3d) {
        const QString out = parser.value(shotOpt);
        if (paths.isEmpty())   // sem exame: captura a tela inicial
            QTimer::singleShot(1500, &w, [&w, out]() {
                w.grab().save(out);
                QApplication::quit();
            });
        QObject::connect(&w, &MainWindow::loadFinished, &w, [&w, out]() {
            QTimer::singleShot(2000, &w, [&w, out]() {
                w.grab().save(out);
                QApplication::quit();
            });
        });
    }
    if (!paths.isEmpty() && !importing)
        QTimer::singleShot(0, &w, [&w, paths]() { w.loadPaths(paths); });
    // fechou de forma inesperada da última vez? oferece reabrir os exames e as medidas
    if (!startupTest && !parser.isSet(shotOpt) && !parser.isSet(dbOpt) && paths.isEmpty())
        QTimer::singleShot(600, &w, [&w]() { w.offerRecovery(); });
    else if (!startupTest)
        session::markRunning(true);

    logging::step("laço de eventos");
    const int rc = app.exec();
    logging::step("encerrando");
    if (!startupTest) {   // saída normal: a próxima abertura não oferece recuperar
        session::markRunning(false);
        session::clear();
    }
    dicomutil::cleanupCodecs();
    return rc;
}
