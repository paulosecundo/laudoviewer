# Mouse e atalhos

No programa, a tecla `F1` mostra este resumo.

## Mouse

| Ação | Resultado |
|---|---|
| Botão esquerdo | ferramenta ativa (padrão: janela/nível) |
| Shift + esquerdo | janela/nível em qualquer ferramenta |
| Botão do meio | mover (pan) |
| Botão direito | zoom |
| Roda | rolar cortes |
| Ctrl + roda | zoom |
| Duplo clique | maximizar / restaurar viewport |
| Arrastar série da lista | abrir no viewport onde soltar |

Na janela/nível, arrastar na horizontal muda a largura (WW) e na vertical muda o nível (WL).

## Ferramentas

| Tecla | Ferramenta | Como usar |
|---|---|---|
| `W` | Janela/nível | arrastar |
| `P` | Mover | arrastar |
| `Z` | Zoom | arrastar para cima/baixo |
| `D` | Distância | arrastar |
| `A` | Ângulo | 3 cliques (vértice no 2º) |
| `C` | Ângulo de Cobb | 4 cliques (duas linhas) |
| `E` | ROI elíptica | arrastar: área, média, DP, mín/máx |
| `B` | ROI retangular | arrastar |
| `X` | Sonda de pixel | clique: fixa o valor |
| `S` | Seta | arrastar (a ponta fica onde começou) |
| `Del` | Apagar a medida sob o cursor | |
| `Ctrl+Del` | Apagar todas as medidas da imagem | |
| `Esc` | Cancelar medida em andamento | |

## Imagem

| Tecla | Ação |
|---|---|
| `0` | janela original do DICOM |
| `1`–`9` | presets de TC: cérebro (80/40), AVC (40/40), partes moles (400/40), pulmão (1500/−600), mediastino (350/50), osso (2000/500), fígado (160/60), angio (600/150), temporal (4000/700) |
| `I` | inverter |
| `R` | restaurar zoom, posição, rotação e janela |
| `H` / `V` | espelhar horizontal / vertical |
| `.` / `,` | girar 90° horário / anti-horário |
| `↑` `↓` `PgUp` `PgDn` `Home` `End` | navegar nos cortes |
| `Espaço` | cine play/pausa |
| `+` / `-` | velocidade do cine |

## Protocolos

| Tecla | Ação |
|---|---|
| `M` | Mamografia: 4 incidências (RCC, LCC, RMLO, LMLO costas com costas) |
| `K` | Comparar com exame anterior do mesmo paciente |
| `N` / `Shift+N` | próxima / página anterior do protocolo (ex.: CC atual × anterior, MLO atual × anterior) |

Ao abrir só mamografia, o protocolo de 4 incidências é aplicado automaticamente. Se o exame anterior da mesma
paciente também estiver aberto, as páginas 2 e 3 mostram CC e MLO lado a lado com o anterior.

Na comparação de TC/RM, o anterior abre na série mais parecida (mesmo plano, descrição e região) e na posição
relativa equivalente. Ao rolar um, o outro acompanha. Se o alinhamento não estiver bom, desligue a
sincronização (`Ctrl+L`), alinhe os dois no mesmo nível anatômico e religue. O deslocamento fica fixado.

## Janela e arquivos

| Tecla | Ação |
|---|---|
| `Ctrl+O` | abrir pasta / CD |
| `Ctrl+Shift+O` | abrir arquivos |
| `Ctrl+C` | copiar imagem (com medidas) para colar no laudo |
| `Ctrl+E` | exportar PNG/JPEG |
| `Ctrl+L` | ligar/desligar sincronização de rolagem |
| `T` | tags DICOM |
| `F` | maximizar viewport |
| `F11` | tela cheia |
