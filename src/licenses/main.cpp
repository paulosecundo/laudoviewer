// Gerenciador de licenças do Natila Dicom Viewer (ferramenta do autor; não vai no instalador)
#include <QApplication>
#include <QStyleFactory>
#include "LicenseManagerWindow.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setOrganizationName(QStringLiteral("LaudoViewer"));
    QApplication::setApplicationName(QStringLiteral("LaudoViewerLicencas"));
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    LicenseManagerWindow w;
    w.show();
    return app.exec();
}
