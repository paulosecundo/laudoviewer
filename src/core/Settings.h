#pragma once
#include <QString>
#include <QStringList>
#include <map>
#include <vector>
#include "WindowPresets.h"
#include "ViewProtocol.h"
#include "OverlayTags.h"

// Estação DICOM remota (PACS, servidor do hospital, outra estação).
struct DicomNode {
    QString name;          // nome amigável
    QString aeTitle;
    QString host;
    int port = 104;
    bool useGet = false;   // baixar com C-GET (não exige cadastrar esta estação no PACS) em vez de C-MOVE
    // Formato pedido ao PACS no C-GET (dicomnet::transferSyntaxNames): 0 automático, 1 Explicit VR Little Endian,
    // 2 Implicit VR Little Endian, 3 JPEG sem perda
    int transferSyntax = 0;
};

// Preferências do usuário, gravadas no registro do Windows (QSettings).
struct AppSettings {
    std::vector<WindowPreset> ctPresets = defaultCtPresets();
    int cacheMb = 2048;
    bool autoMammoProtocol = true;
    bool autoOrient = true;          // cortes fora da orientação padrão giram/espelham sozinhos (anterior para cima...)
    bool autoUpdate = true;          // procura, baixa e instala as versões novas (página de versões do GitHub)
    bool mprSeparateWindow = true;   // MPR em 3 planos numa janela própria (a janela principal fica como estava)
    bool syncWindowDefault = true;   // propaga janela/nível entre séries da mesma modalidade
    bool syncZoomDefault = false;    // propaga zoom/posição
    bool smoothInterpolation = true;
    bool useGpu = true;                 // 3D na placa de vídeo (OpenGL), com volta automática para a CPU
    bool showOverlay = true;
    bool showStudyRank = true;       // rótulo ATUAL / ANTERIOR n no topo de cada quadro
    bool showSeriesName = true;      // nome da série em destaque embaixo de cada quadro
    std::vector<overlaytags::OverlayTag> overlayTags = overlaytags::defaults();   // TAGS DICOM nos cantos da imagem
    QStringList overlayHidden;       // textos do programa desligados (ids de overlaytags::builtins)
    int magnifierSize = 260;         // px
    double magnifierFactor = 2.5;
    bool toolbarText = false;
    int rightButtonTool = 2;         // ferramenta do botão direito (índice de Tool; 2 = zoom)
    int shiftDragTool = 2;           // Shift + arrastar com o esquerdo (índice de Tool; 2 = zoom)
    int ctrlDragTool = 1;            // Ctrl + arrastar com o esquerdo (1 = mover)
    int middleButtonTool = 1;        // botão do meio (1 = mover)        // nomes sob os ícones da barra de ferramentas
    // Atalhos trocados pelo usuário: id do comando → tecla (QKeySequence::PortableText; vazio = sem atalho).
    // Comandos ausentes usam o atalho padrão.
    std::map<QString, QString> shortcuts;
    QStringList toolbarItems;
    // Protocolos de visualização por tipo de exame (aplicados ao abrir, se autoViewProtocol)
    std::vector<ViewProtocol> viewProtocols = protocol::examples();
    bool autoViewProtocol = true;
    // Contador de vértebras: rótulo do 1º clique num exame e sentido (+1 = descendo para os pés, −1 = subindo)
    QString vertebraStart = QStringLiteral("C2");
    int vertebraDirection = 1;
    bool vertebraAsk = true;             // perguntar o rótulo no 1º clique de cada exame        // barra personalizada: ids dos comandos na ordem ("|" = separador); vazio = padrão

    // Banco de exames e rede DICOM
    QString libraryDir;              // vazio = Documentos/LaudoViewer/Biblioteca
    bool importCopy = true;          // importar copia os arquivos para a biblioteca
    int cleanupDays = 0;             // apagar da biblioteca exames com mais de N dias (0 = nunca)
    QString localAeTitle = QStringLiteral("LAUDOVIEWER");
    int localPort = 11112;
    bool serverAutoStart = false;    // ligar o recebimento ao abrir o programa
    std::vector<DicomNode> nodes;
    bool autoFetchPrior = true;      // ao abrir um exame, baixar do 1º PACS o anterior mais recente do paciente

    // Só nesta execução (não gravado)
    bool hidePatientData = false;    // oculta nome, ID, nascimento e instituição na tela (aula, captura de tela)
    bool databaseEnabled = true;     // false com --sem-banco (visualizador gravado no CD)

    QString effectiveLibraryDir() const;

    static AppSettings load();
    void save() const;
};

// Configuração em uso (carregada no início, atualizada pela tela de configurações).
AppSettings& appSettings();
