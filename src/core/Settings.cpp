#include <algorithm>
#include "Settings.h"
#include <QDir>
#include <QSettings>
#include <QStandardPaths>

AppSettings& appSettings()
{
    static AppSettings s = AppSettings::load();
    return s;
}

QString AppSettings::effectiveLibraryDir() const
{
    if (!libraryDir.trimmed().isEmpty())
        return libraryDir;
    const QString docs = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QDir(docs.isEmpty() ? QDir::homePath() : docs).filePath(QStringLiteral("LaudoViewer/Biblioteca"));
}

AppSettings AppSettings::load()
{
    AppSettings a;
    QSettings s;
    s.beginGroup(QStringLiteral("preferencias"));
    a.cacheMb = s.value(QStringLiteral("cacheMb"), a.cacheMb).toInt();
    a.autoMammoProtocol = s.value(QStringLiteral("autoMammoProtocol"), a.autoMammoProtocol).toBool();
    a.autoOrient = s.value(QStringLiteral("orientacaoAutomatica"), a.autoOrient).toBool();
    a.mprSeparateWindow = s.value(QStringLiteral("mprJanelaSeparada"), a.mprSeparateWindow).toBool();
    a.autoUpdate = s.value(QStringLiteral("atualizacaoAutomatica"), a.autoUpdate).toBool();
    a.cleanupDays = std::max(0, s.value(QStringLiteral("limpezaDias"), a.cleanupDays).toInt());
    a.syncWindowDefault = s.value(QStringLiteral("syncWindow"), a.syncWindowDefault).toBool();
    a.syncZoomDefault = s.value(QStringLiteral("syncZoom"), a.syncZoomDefault).toBool();
    a.smoothInterpolation = s.value(QStringLiteral("smooth"), a.smoothInterpolation).toBool();
    a.useGpu = s.value(QStringLiteral("usarGpu"), a.useGpu).toBool();
    a.showOverlay = s.value(QStringLiteral("overlay"), a.showOverlay).toBool();
    a.showStudyRank = s.value(QStringLiteral("rotuloAtualAnterior"), a.showStudyRank).toBool();
    a.showSeriesName = s.value(QStringLiteral("nomeDaSerie"), a.showSeriesName).toBool();
    if (s.contains(QStringLiteral("tagsNaImagem")))
        a.overlayTags = overlaytags::fromJson(s.value(QStringLiteral("tagsNaImagem")).toString());
    a.overlayHidden = s.value(QStringLiteral("textosOcultos")).toString().split(QLatin1Char(','), Qt::SkipEmptyParts);
    a.magnifierSize = s.value(QStringLiteral("magnifierSize"), a.magnifierSize).toInt();
    a.magnifierFactor = s.value(QStringLiteral("magnifierFactor"), a.magnifierFactor).toDouble();
    a.libraryDir = s.value(QStringLiteral("biblioteca"), a.libraryDir).toString();
    a.importCopy = s.value(QStringLiteral("importarCopiando"), a.importCopy).toBool();
    a.localAeTitle = s.value(QStringLiteral("aeTitle"), a.localAeTitle).toString();
    a.localPort = s.value(QStringLiteral("porta"), a.localPort).toInt();
    a.serverAutoStart = s.value(QStringLiteral("servidorAutomatico"), a.serverAutoStart).toBool();
    a.autoFetchPrior = s.value(QStringLiteral("buscarAnterior"), a.autoFetchPrior).toBool();
    a.toolbarText = s.value(QStringLiteral("nomesNaBarra"), a.toolbarText).toBool();
    a.toolbarItems = s.value(QStringLiteral("barraFerramentas")).toStringList();
    if (s.contains(QStringLiteral("protocolosVisualizacao")))
        a.viewProtocols = protocol::fromJson(s.value(QStringLiteral("protocolosVisualizacao")).toString());
    a.autoViewProtocol = s.value(QStringLiteral("protocoloAutomatico"), a.autoViewProtocol).toBool();
    a.rightButtonTool = s.value(QStringLiteral("botaoDireito"), a.rightButtonTool).toInt();
    a.vertebraStart = s.value(QStringLiteral("vertebraInicial"), a.vertebraStart).toString();
    a.vertebraDirection = s.value(QStringLiteral("vertebraSentido"), a.vertebraDirection).toInt() >= 0 ? 1 : -1;
    a.vertebraAsk = s.value(QStringLiteral("vertebraPerguntar"), a.vertebraAsk).toBool();
    a.middleButtonTool = s.value(QStringLiteral("botaoMeio"), a.middleButtonTool).toInt();
    a.shiftDragTool = s.value(QStringLiteral("shiftArrastar"), a.shiftDragTool).toInt();
    a.ctrlDragTool = s.value(QStringLiteral("ctrlArrastar"), a.ctrlDragTool).toInt();
    s.beginGroup(QStringLiteral("atalhos"));
    for (const QString& k : s.childKeys())
        a.shortcuts[k] = s.value(k).toString();
    s.endGroup();
    const int nn = s.beginReadArray(QStringLiteral("estacoes"));
    for (int i = 0; i < nn; ++i) {
        s.setArrayIndex(i);
        DicomNode d;
        d.name = s.value(QStringLiteral("nome")).toString();
        d.aeTitle = s.value(QStringLiteral("ae")).toString();
        d.host = s.value(QStringLiteral("host")).toString();
        d.port = s.value(QStringLiteral("porta"), 104).toInt();
        d.useGet = s.value(QStringLiteral("cget"), false).toBool();
        d.transferSyntax = qBound(0, s.value(QStringLiteral("sintaxe"), 0).toInt(), 3);
        if (!d.aeTitle.isEmpty() && !d.host.isEmpty())
            a.nodes.push_back(d);
    }
    s.endArray();
    const int n = s.beginReadArray(QStringLiteral("presetsTC"));
    if (n > 0) {
        a.ctPresets.clear();
        for (int i = 0; i < n; ++i) {
            s.setArrayIndex(i);
            WindowPreset p;
            p.name = s.value(QStringLiteral("nome")).toString();
            p.width = s.value(QStringLiteral("largura")).toDouble();
            p.center = s.value(QStringLiteral("nivel")).toDouble();
            p.shortcut = QString::number(i + 1);
            if (!p.name.isEmpty() && p.width > 0)
                a.ctPresets.push_back(p);
        }
        if (a.ctPresets.empty())
            a.ctPresets = defaultCtPresets();
    }
    s.endArray();
    s.endGroup();
    return a;
}

void AppSettings::save() const
{
    QSettings s;
    s.beginGroup(QStringLiteral("preferencias"));
    s.setValue(QStringLiteral("cacheMb"), cacheMb);
    s.setValue(QStringLiteral("autoMammoProtocol"), autoMammoProtocol);
    s.setValue(QStringLiteral("orientacaoAutomatica"), autoOrient);
    s.setValue(QStringLiteral("mprJanelaSeparada"), mprSeparateWindow);
    s.setValue(QStringLiteral("atualizacaoAutomatica"), autoUpdate);
    s.setValue(QStringLiteral("limpezaDias"), cleanupDays);
    s.setValue(QStringLiteral("syncWindow"), syncWindowDefault);
    s.setValue(QStringLiteral("syncZoom"), syncZoomDefault);
    s.setValue(QStringLiteral("smooth"), smoothInterpolation);
    s.setValue(QStringLiteral("usarGpu"), useGpu);
    s.setValue(QStringLiteral("overlay"), showOverlay);
    s.setValue(QStringLiteral("rotuloAtualAnterior"), showStudyRank);
    s.setValue(QStringLiteral("nomeDaSerie"), showSeriesName);
    s.setValue(QStringLiteral("tagsNaImagem"), overlaytags::toJson(overlayTags));
    s.setValue(QStringLiteral("textosOcultos"), overlayHidden.join(QLatin1Char(',')));
    s.setValue(QStringLiteral("magnifierSize"), magnifierSize);
    s.setValue(QStringLiteral("magnifierFactor"), magnifierFactor);
    s.setValue(QStringLiteral("biblioteca"), libraryDir);
    s.setValue(QStringLiteral("importarCopiando"), importCopy);
    s.setValue(QStringLiteral("aeTitle"), localAeTitle);
    s.setValue(QStringLiteral("porta"), localPort);
    s.setValue(QStringLiteral("servidorAutomatico"), serverAutoStart);
    s.setValue(QStringLiteral("buscarAnterior"), autoFetchPrior);
    s.setValue(QStringLiteral("nomesNaBarra"), toolbarText);
    s.setValue(QStringLiteral("protocolosVisualizacao"), protocol::toJson(viewProtocols));
    s.setValue(QStringLiteral("protocoloAutomatico"), autoViewProtocol);
    if (toolbarItems.isEmpty())
        s.remove(QStringLiteral("barraFerramentas"));
    else
        s.setValue(QStringLiteral("barraFerramentas"), toolbarItems);
    s.setValue(QStringLiteral("botaoDireito"), rightButtonTool);
    s.setValue(QStringLiteral("vertebraInicial"), vertebraStart);
    s.setValue(QStringLiteral("vertebraSentido"), vertebraDirection);
    s.setValue(QStringLiteral("vertebraPerguntar"), vertebraAsk);
    s.setValue(QStringLiteral("botaoMeio"), middleButtonTool);
    s.setValue(QStringLiteral("shiftArrastar"), shiftDragTool);
    s.setValue(QStringLiteral("ctrlArrastar"), ctrlDragTool);
    s.remove(QStringLiteral("atalhos"));
    s.beginGroup(QStringLiteral("atalhos"));
    for (const auto& kv : shortcuts)
        s.setValue(kv.first, kv.second);
    s.endGroup();
    s.remove(QStringLiteral("estacoes"));
    s.beginWriteArray(QStringLiteral("estacoes"), int(nodes.size()));
    for (int i = 0; i < int(nodes.size()); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("nome"), nodes[i].name);
        s.setValue(QStringLiteral("ae"), nodes[i].aeTitle);
        s.setValue(QStringLiteral("host"), nodes[i].host);
        s.setValue(QStringLiteral("porta"), nodes[i].port);
        s.setValue(QStringLiteral("cget"), nodes[i].useGet);
        s.setValue(QStringLiteral("sintaxe"), nodes[i].transferSyntax);
    }
    s.endArray();
    s.remove(QStringLiteral("presetsTC"));
    s.beginWriteArray(QStringLiteral("presetsTC"), int(ctPresets.size()));
    for (int i = 0; i < int(ctPresets.size()); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("nome"), ctPresets[i].name);
        s.setValue(QStringLiteral("largura"), ctPresets[i].width);
        s.setValue(QStringLiteral("nivel"), ctPresets[i].center);
    }
    s.endArray();
    s.endGroup();
}
