# Design: Motor gráfico próprio, bandeja/background/autostart, redesign e paginação

Data: 2026-12-29
Status: Aprovado para implementação incremental (pedido explícito do usuário para ir implementando progressivamente)

## 1. Objetivos

1. Ter **motor gráfico próprio** integrado ao app (binário próprio `lwe-engine` + plugin próprio de layer-shell), em vez de depender do binário externo `linux-wallpaperengine` como runtime padrão. O motor externo continua disponível apenas como opção explícita de compatibilidade ("Motor externo") nas Configurações.
2. Incorporar as capacidades úteis dos motores KDE (`linux-wallpaperengine-kde`), MPRIS/AzPepoze e do Wallpaper Engine oficial (pesquisa web: WE 2.9 e site oficial).
3. Rodar em **segundo plano** e com **ícone na bandeja do sistema (system tray)**, **iniciar com o sistema** (XDG autostart `.desktop`, funciona no Hyprland sem depender de KDE/systemd, sem conflito com instância única), e **iniciar em segundo plano** (oculto, restaurando wallpapers). Todas essas opções ficam em **Configurações**.
4. **Redesign moderno** da interface (sidebar, grid/lista, painel de detalhes, badges de wallpaper ativo, temas consistentes) com **paginação** real na biblioteca.
5. Segurança e limites preservados: Steam Workshop somente leitura; não modificar `/home/nandex/Aplicativos/linux-wallpaperengine-mpris`; sem wallpapers do tipo `Application` (WE 2.9 removeu por segurança); não tocar no wallpaper ativo do desktop em testes sem confirmação explícita (testes de render em `--window` ou offscreen).

## 2. Arquitetura do motor próprio

### 2.1 Processos

- **Processo GUI/daemon (`linux-wallpaper-engine`)**: Qt Widgets `QApplication` (para `QSystemTrayIcon`), Qt Quick QML UI, `WallpaperDaemon`, scanner Workshop, config, IPC `HyprlandIpc`, políticas de pausa/bateria/idle/lock, playlists, tray, autostart, instância única. Não carrega Chromium nem renderizadores no processo da UI.
- **Processo de render (`lwe-engine`)**: um processo filho por slot (`output` ou janela de teste), gerenciado por `WallpaperProcess`.
  - Isolamento de falhas (crash em shader/JS/Chromium afeta só aquele monitor) e `SIGSTOP`/`SIGCONT` continua possível como fallback.
  - Pausa primária **via comando no socket** (`{"cmd":"pause"}` / `{"cmd":"play"}`): pausa vídeo (`MediaPlayer.pause()`), silencia áudio, pausa animações/QML (`running: !paused`), reduz ticks de cena e informa `visibility`/`lifecycle` ao WebEngine — **sem travar o ack de `configure` do compositor** (diferente de SIGSTOP em pausas longas). Fallback automático para `SIGSTOP`/`SIGCONT` se o socket não responder.
  - Socket de controle próprio (`QLocalServer`) em `$XDG_RUNTIME_DIR/linux-wallpaperengine/<key>.sock` (mesmo caminho/convenção de chave do `ControlClient` atual).
    - Compatível com o payload JSON existente de `EngineSwitchRequest` (`path`, `properties`, `transition`, `transition_time_ms`, `transition_mode`, `scaling`, `volume`, `muted`, `audio_device`, `audio_processing`, `fps`) — logo `ControlClient::tryHandoff` e `syncPropertiesLive` funcionam sem reescrita. Responde `{"ok":true}`.
    - Comandos extras (`{"cmd": ...}`): `"switch"`, `"property"` (`key`,`value`), `"effects"` (`effects` map), `"pause"`, `"play"`, `"fps"` (`fps`), `"volume"` (`volume`,`muted`), `"scaling"` (`scaling`), `"audio"` (`bands` array para visualizadores externos), `"screenshot"` (`path`), `"ping"`.

### 2.2 Layer-shell nativo no Qt 6 (sem `layer-shell-qt` e sem depender de KDE)

- Biblioteca de plugin `lwe-layer-shell` (`src/engine/layershell/`) implementando a API oficial documentada nos headers privados do Qt Wayland (`Qt6WaylandClientPrivate`):
  - `QWaylandShellIntegrationPlugin` com `IID "org.qt-project.Qt.WaylandClient.QWaylandShellIntegrationFactoryInterface.5.3"`.
  - `LayerShellIntegration` (`QWaylandShellIntegration`): `initialize()` faz bind de `zwlr_layer_shell_v1` (v4) no `wl_registry` do `QWaylandDisplay` (usando `wayland-scanner` gerado em build time a partir de `protocols/wlr-layer-shell-unstable-v1.xml`, licença MIT preservada) com `wl_display_roundtrip`. `createShellSurface()` retorna `LayerShellSurface`.
  - `LayerShellSurface` (`QWaylandShellSurface`): cria `zwlr_layer_surface_v1` sobre a `wl_surface` real do `QWindow` (logo **não** cria `xdg_surface` — o hook do shell acontece em `QWaylandWindow::initWindow()`), define layer (`background` por padrão; `bottom`/`top`/`overlay` opcionais), anchor nos 4 lados, `exclusive_zone = -1` (background/bottom) ou `0`, `keyboard_interactivity = none` (ou `on_demand` se `interactive`), tamanho, `configure` listener com `ack_configure` + `resizeFromApplyConfigure` + `applyConfigureWhenPossible`, `wantsDecorations() = false`.
  - Input region: vazio (`wl_surface_set_input_region` com região 0×0) quando `mouseInput` é falso — cliques passam para a área de trabalho do Hyprland. Com `mouseInput` true, `QWaylandWindow` entrega mouse/teclado nativamente para a cena Qt Quick (cenas interativas e web wallpapers).
- `lwe-engine` antes de criar `QGuiApplication` configura:
  - `qputenv("QT_WAYLAND_SHELL_INTEGRATION", "lwe-layer-shell")` (quando não em modo `--window` e plataforma for `wayland`);
  - `QT_PLUGIN_PATH` incluindo a pasta que contém `wayland-shell-integration/liblwe-layer-shell.so` (pasta de build `<build>/plugins` e pasta instalada `<prefix>/lib/linux-wallpaper-engine/plugins` ou relativa ao executável).
- A janela de render é um **`QQuickView`** (Qt Quick Scene Graph OpenGL sobre Wayland nativo). Isso permite usar dentro do próprio motor:
  - `VideoOutput` + `MediaPlayer` (`Qt6Multimedia`, backend ffmpeg do `qt6-multimedia-ffmpeg` com hw decode) para vídeo.
  - `WebEngineView` (`Qt6WebEngineQuick`, `QtWebEngineQuick::initialize()` antes do `QGuiApplication` dentro do `lwe-engine`) com servidor HTTP local `127.0.0.1` (`WebLocalServer` via `QTcpServer`, proteção contra path traversal, MIME types, Range requests) e shim JS via `QWebEngineScript` em `DocumentCreation`.
  - `Item`/`Image`/`Text`/`ShaderEffect`/`QtQuick.Particles` para Scene/Imagem/Quick Effects/Transições/partículas 2D e áudio-FFT.

## 3. Formatos próprios e cenas

### 3.1 `.pkg` (`PkgArchive`)

- Leitura via `QFile` + `QByteArray`/mmap opcional; índice em memória `(name, offset, size)` com checagem de limites.
- Magic `PKGV` em 0 ou 4; versão ASCII de 4 dígitos ou uint32 LE; `uint32` `file_count`; por entrada `uint32 len` + bytes do nome + `uint32 offset` + `uint32 size`; offsets de dados relativos a `data_start` (posição após a tabela).
- Sanitização de path (rejeita `..`, caminho absoluto, `\` convertido para `/`), `read(name)` (case-insensitive e tolerante a prefixo `./`), `materialize(cacheDir)` (extrai apenas arquivos ausentes/desatualizados para `~/.cache/linux-wallpaper-engine/pkg/<hash>/` — nunca escreve na Workshop). `project.json` do diretório do `.pkg` é associado quando existir fora do pacote.

### 3.2 `.tex` (`TexDecoder`)

- Header conforme layout verificado nos pacotes reais:
  - bytes `0..7` `TEXVxxxx` + NUL em 8; `9..16` `TEXI0001` + NUL em 17;
  - `u32` em 18 `format_id`, 22 `flags`, 26 skip, 30 skip, 34 `image_width`, 38 `image_height`, depth u32 se `flags & 0x40`, skip u32, magic de 8 bytes `TEXBxxxx` + NUL, `image_count` u32, extra u32 para `TEXB0003`/`TEXB0004` (+ outro u32 para `TEXB0004`).
- Mips por imagem: `mip_count` u32; por mip: `w`, `h` (e depth se `flags&0x40`), e para container != `TEXB0001`: `isLz4` u32, `decompSize` u32; depois `dataSize` u32 + payload.
- Decodifica o mip 0 da `image_index` pedida (ou todas as imagens quando necessário para sprites):
  - Payload `ftyp` em offset 4 → MP4 embutido (`isVideo = true`, retorna bytes para salvar em cache e reproduzir como vídeo).
  - Imagem embutida (PNG/JPEG) detectada por `QImage::fromData`.
  - Senão LZ4 (`LZ4_decompress_safe`, limite de tamanho seguro p.ex. 512 MiB) ou raw; crop de padding de mip (uncompressed rows / BC blocks) conforme dimensões de imagem vs mip.
  - Formatos suportados: `0` RGBA8 (4 bpp), `8` RG8 (2 bpp), `9` R8 (1 bpp → cinza), `1` e `7` DXT1/BC1 (8 bytes/bloco, incluindo modo 3 cores + alpha transparente), `2` e `6` DXT3/BC2 (16 bytes/bloco, alpha explícito 4 bits), `4` DXT5/BC3 (16 bytes/bloco, alpha interpolado 3 bits). Formato desconhecido retorna erro explícito.
  - Sprites animados (`flags & 4`, bloco `TEXS0001`/`TEXS0002`/`TEXS0003`): lê `frame_count` e frames (`image_index`, `duration`, rects `x,y,w,h` floats; para `TEXS0001` layout u32 legado) para animação em shader/QML.

### 3.3 `scene.json`, modelos, materiais, propriedades e SceneScript

- Coordenadas WE: origem da cena no centro da tela, **+Y para cima**. Mapeamento para Qt Quick (Y para baixo):
  - Centro de design: `orthogonalprojection` (`"w h"` ou `{width,height}`) ou `1920x1080` padrão; canvas escalado uniformemente (`fit`) para preencher conforme `scaling`.
  - Camada com `size` `(w,h)` e `origin` `(ox,oy)`: posicionamento no `Item` em `x = ox - w/2`, `y = -oy - h/2`, `rotation = -angles.z`, escala `xScale`/`yScale` via `Scale`.
- Resolução de camadas:
  - `type` ausente com `image` → camada de imagem; `image` (`models/<x>.json`) → `material` (`materials/<x>.json`) → `passes[0].textures[0]` (resolve `"foo"` → `materials/foo.tex`, `foo.tex`, caminho exato, ou asset base do WE quando `assetsDir` configurado; imagem PNG/JPG direta também funciona). Texturas carregadas via `QQuickImageProvider` (`image://lwetex/...`) usando `TexDecoder` + `PkgArchive`.
  - Texto (`text` string ou `{value, script, scriptproperties}`): renderiza `Text` com `pointsize`, `color`, `maxwidth`, `horizontalalign`, `font` (local `fonts/*.ttf` via `FontLoader` quando disponível).
  - Partículas (`particle` string ou objeto com `file` → `particles/*.json`): mapeia `emitter` (`rate`, `directions`, `distancemin/max`), `initializer` (`lifetimerandom`, `sizerandom`, `velocityrandom`, `colorrandom`, `angularvelocityrandom`), `operator` (`movement` gravidade/drag, `alphafade`), `maxcount` e textura de `material` para `QtQuick.Particles` (`ParticleSystem` + `Emitter` + `ImageParticle` + `Gravity`/`Friction`/`Direction`/`Turbulence`).
  - Visibilidade (`visible` bool ou `{user: key}`), `alpha`, `color` (`"r g b"` ou `[r,g,b]` ou `{"user":...}`), `brightness`, `parallaxDepth`, `scale`, `angles`, `size`, `origin` — todos resolvendo valores `{user: propKey, value: fallback}` com as propriedades efetivas do usuário. Condições de objeto/efeito quando presentes.
- Animações keyframe (`{"animation": {"c0": [...]}}` em `origin`/`scale`/`angles`/`alpha` etc.): interpolação de curvas lineares/suaves (`t` por `frame`/30 ou tempo em segundos) em função pura C++ testada.
- SceneScript (`SceneScript` com `QJSEngine`):
  - Remove `export ` de `var`/`function`/`const`/`let` de topo para execução no `QJSEngine`.
  - Implementa `createScriptProperties()` encadeável (`.addCheckbox({name,label,value})`, `.addSlider({name,label,min,max,value})`, `.addText`/`.addString`, `.addDropdown`, `.finish()`), preenchido por `scriptproperties` (valores do script) e sobrescrito por overrides do usuário.
  - Executa `update(value)` inicialmente e a cada tick de cena (limitado a e.g. 30 Hz, somente quando `visible` e sem pausa) com `value` convertido para string/número/`Vec3 {x,y,z}`; globals `input.cursorWorldPosition` (Y-up centrado), `input.cursorPosition`, `engine.canvasSize` (`{x,y}`), `engine.frameRate`.
  - Falhas de script são logadas uma vez por camada e caem no valor estático — nunca derrubam o render.
  - Objetos `sound`: som ambiente via `QMediaPlayer` (volume do monitor, loop, mute em pause), limitações documentadas.
  - Modelos 3D skinned/morphs/puppets físicos e shaders HLSL proprietários arbitrários: **não** prometem paridade total; efeitos desconhecidos são ignorados com log e contador `unsupportedEffects` reportado pelo worker (visível no `--doctor`/status). Efeitos comuns mapeados para GLSL próprio: `opacity`, `colorkey`, `brightness`/tint, `scroll` (UV), `blur` simples, `pulse`/`shake`/`waves` (animação de vértice/fragmento).

### 3.4 Web wallpapers próprios

- `WebLocalServer` em `127.0.0.1` (porta efêmera) servindo somente arquivos dentro da raiz do wallpaper (canonical path check), MIME correto, Range `bytes=`, headers CORS permissivos para a origem local.
- Shim JS em `QWebEngineScript` (`DocumentCreation`, `MainWorld`, subframes permitidos conforme config) implementando:
  - `window.wallpaperPropertyListener` com `applyUserProperties(props)` (formato `{key: {value: ...}}`), `applyGeneralProperties` (fps, volume/mute, parallax quando aplicável) e entrega imediata das propriedades já conhecidas (fila em `window.__lwePropertyQueue` + replay quando o listener é registrado).
  - `window.wallpaperRegisterAudioListener(cb)` (chamado com array `[64..128]` de floats 0..1 em frequência limitada quando áudio ativo e não pausado).
  - `window.wallpaperRegisterMediaMetadataListener(cb)`, `window.wallpaperRegisterMediaPlaybackListener(cb)` e eventos `wallpaperMedia...` compatíveis alimentados pelo monitor MPRIS próprio.
  - `window.wallpaperSetPaused` / pausa via `document.visibilityState` override + `window.wallpaperOnPause`/`OnResume` e `QWebEnginePage` lifecycle quando pausado.
- Áudio: `AudioSpectrum` (PulseAudio `pa_simple` monitor source + FFTW3f 1024/2048 → bandas logarítmicas normalizadas com ganho `audioSensitivity`) rodando em thread própria, emitindo sinal Qt para QML (visualizador nativo) e JS (web).
- MPRIS: `MprisMonitor` (`Qt6DBus`) listando `org.mpris.MediaPlayer2.*`, `PropertiesChanged`, extraindo `xesam:title`, `xesam:artist`, `xesam:album`, `mpris:artUrl`, `mpris:length`, `PlaybackStatus`, posição.

## 4. Features do WE oficial + motores KDE/MPRIS incorporadas

- **Regras de pausa** (todas por monitor quando identificável, aplicadas também ao motor externo):
  - Fullscreen (`pauseOnFullscreen` + `pauseOnFullscreenApps` filtro de classes) — existente, refinado com `fullscreenMode` (1 = maximizado, 2 = fullscreen real, com fallback por `fullscreenClient`).
  - Maximizado (`pauseOnMaximized`, separado de fullscreen real — capacidade do motor KDE/WE).
  - Bateria (`pauseOnBattery`) + **FPS reduzido na bateria** (`fpsOnBattery`, aplicado live via socket sem reiniciar, útil mesmo sem pausa total na bateria).
  - Ociosidade (`idlePauseSeconds` > 0 via `IdleHint` do systemd-logind quando disponível).
  - Sessão bloqueada (`pauseOnLock` via `LockedHint` do logind quando disponível).
  - Pausa manual global + por monitor.
- **Áudio**: volume/mute/dispositivo de saída por monitor ou global; `automuteOthers` (silencia wallpaper quando outro app reproduz áudio via PulseAudio sink-inputs — função pura de decisão testada); `audioSensitivity` para visualizadores; mute automático quando pausado.
- **Playlists / Slideshows** (recurso central do WE):
  - Modo intervalo (`intervalMinutes`, `shuffle` sem repetir o item imediatamente) e modo **Dia/Noite / horários** (`schedule`: lista `{time: "HH:mm", wallpaper: path}`, o item ativo é o último horário `<= agora` com wrap de meia-noite — WE 2.9 Day/Night Playlists).
  - `random` na transição suportado (`transition: "random"` escolhe um estilo aleatório a cada troca).
  - Start/stop/next, status na UI e no tray, persistência em `config.json`, transição configurada e respeito ao `transitionMode`.
- **Transições próprias** (em GLSL `ShaderEffect` ou compositor de texturas): catálogo com os 27 nomes conhecidos do WE/AzPepoze (`fade`, `mosaic`, `diffuse`, `horizontal_slide`, `vertical_slide`, `horizontal_fade`, `vertical_fade`, `clouds`, `burnt_paper`, `circular`, `zipper`, `door`, `lines`, `zoom`, `drip`, `pixelate`, `bricks`, `paint`, `fade_to_black`, `twister`, `black_hole`, `crt`, `radial_wipe`, `glass_shatter`, `bullets`, `ice`, `boilover`) com shaders GLSL reais para cada estilo visual (crossfade, slides, wipes geométricos, dissolve por hash/noise, pixelate/mosaic, zoom, fade_to_black, radial_wipe, blinds/lines, CRT scanlines, twirl/distortion). `none` = corte seco; `random` = aleatório. `freeze`/`continue` controlam se o wallpaper antigo congela durante a transição (para `freeze`, captura/grab do item antigo via `QQuickWindow` ou congela o contador de tempo do item antigo; implementação por `Item` antigo retido no overlay com animações pausadas quando `freeze` e removido ao fim da animação — sem snapshot necessário, pois vídeo antigo pausa e cena antiga congela).
- **Quick Effects** (WE 2.9 + KDE): brilho, contraste, saturação, matiz (hue), zoom, offset X/Y, flip H/V, cor de preenchimento/corner, aplicados em qualquer tipo (vídeo, web, scene) via camada `ShaderEffect` com uniforms live, persistidos por wallpaper (`wallpaperEffects`) e enviados ao vivo sem reiniciar o motor. Presets/Quick Effects one-click na UI (ex.: Noite/Sépia/Alto contraste/Vivid/Reset).
- **Controle de objetos** (`--disable-object` / visibilidade por camada): desativar objetos específicos de uma cena por nome/id (`disabledObjects` por wallpaper) na UI de propriedades/scene.

## 5. Bandeja, segundo plano, instância única e autostart

- `AppConfig` novos campos (persistidos e editáveis em Configurações):
  - `renderEngine` (`"native"` padrão | `"external"`), `nativeEngineBinary` (override opcional), `assetsDir` (auto-detectado do Steam `wallpaper_engine/assets` quando vazio para materiais/effects base).
  - `showTrayIcon` (true), `minimizeToTray` (true), `closeToTray` (true).
  - `startWithSystem` (false), `startInBackground` (true — inicia sem janela, com daemon + wallpapers restaurados quando `restoreOnStartup` true), `restoreOnStartup` (true).
- **Autostart**: `AutostartManager` grava/remove `~/.config/autostart/linux-wallpaper-engine.desktop` (ou `LWE_AUTOSTART_DIR` para testes) com `Exec="<binary>" --autostart` e `--hidden` quando `startInBackground`. Funciona nativamente no Hyprland (xdg-autostart) sem exigir systemd. Quando `startWithSystem` ativado por Configurações, evita conflito com unit systemd antiga:
  - O `install.sh` passa a instalar também `lwe-engine` e o plugin `lwe-layer-shell`, e a unit `systemd --user` recebe `--autostart --hidden` para não abrir janela no boot.
  - `AutostartManager` usa XDG autostart como mecanismo gerenciado pela UI; o `SingleInstance` impede daemons duplicados de qualquer forma (o segundo processo encaminha o comando e sai com código 0).
- **Instância única**: `SingleInstance` com `QLockFile` (`$XDG_RUNTIME_DIR/linux-wallpaper-engine/app.lock`) + `QLocalServer` (`.../app.sock`). Segunda execução do app envia JSON (`{"cmd":"show"}` por padrão, `{"cmd":"apply","path":...,"output":...}` para `--apply`, `{"cmd":"restore"}` para `--autostart` sem show se já rodando) e aguarda ack até 2s antes de sair.
- **Tray** (`TrayController` com `QSystemTrayIcon`):
  - Ícone próprio desenhado/gerado (ou `icon` do tema fallback) quando `showTrayIcon` true.
  - Menu: Mostrar/Ocultar janela (ou duplo clique no ícone), Pausar/Retomar tudo (sincronizado com `daemon.paused`), Próximo wallpaper (avança playlist ativa ou escolhe próximo item/favorito), submenu Recentes (até 8) e Favoritos (até 8), Próxima transição não necessária, Parar wallpapers (confirmar? não destrutivo a arquivos; apenas remove render), Configurações (abre janela no diálogo de settings), Sair (encerra daemon e filhos limpos).
  - `closeToTray`: evento `QCloseEvent` ignora e esconde janela quando habilitado e tray disponível (se tray indisponível, fecha normalmente para nunca deixar processo inacessível sem janela). `minimizeToTray`: `visibilityChanged` para `Hidden`/`Minimized` conforme opção.

## 6. Redesign da UI e Paginação

- Tema escuro moderno consistente (`Basic` style customizado ou componentes próprios com tokens de cor, raio 10px, superfícies `#0f1219`, `#171c26`, `#1f2633`, borda `#2a3342`, acento `#6c8cff`).
- Layout principal:
  - **Sidebar esquerda** (220px): logo/nome, navegação "Biblioteca", "Favoritos", "Playlists", "Recentes", filtro rápido por tipo (Todos, Vídeo, Scene, Web), tags populares, rodapé com indicador de motor ativo (`Próprio`/`Externo`) e botão Pausar/Retomar.
  - **Barra superior**: título da seção, campo de busca com botão limpar, filtro de tipo/tag, ordenação (`title`, `author`, `type`) + direção, alternância Grid/Lista, contador de resultados e botão Atualizar biblioteca.
  - **GridView** de cards 16:9 (preview assíncrono, badge de tipo, estrela de favorito clicável, badge "Ativo • OUTPUT" quando `daemon.activeWallpapers` contém o path, ação rápida "Aplicar" no hover) ou **ListView** compacta conforme modo.
  - **Barra de paginação** no rodapé da área de conteúdo: "Página X de Y (N wallpapers)", botões Anterior/Próxima, números de página (janela ao redor da atual + primeira/última), seletor de itens por página (12, 24, 48, 96; persistido em config `pageSize`).
  - **Painel direito de detalhes** (360px): preview grande, título/autor/tags, seletor de destino (Todos os monitores, janela de teste — sem tocar desktop —, ou cada output com seu wallpaper atual), botões Aplicar / Parar, abas:
    - **Propriedades**: controles por tipo com slider deslizante + valor numérico (substitui SpinBox cru), Switch, ComboBox, cor com `ColorDialog`, texto; propriedades ricas (divisores/info exibidos como labels read-only quando `text` markdown/info).
    - **Efeitos rápidos**: sliders live de Brilho/Contraste/Saturação/Matiz/Zoom/OffsetX/OffsetY, checkboxes Flip H/V e presets (Normal, Noite, Sépia, Vívido, Preto e branco), salvos por wallpaper e aplicados sem reiniciar (no motor próprio) ou via handoff quando suportado.
    - **Camadas** (para Scene): lista de objetos da cena com toggle de visibilidade (`disabledObjects`).
- **Diálogo de Configurações** com navegação lateral por seções:
  1. **Sistema e Bandeja**: Mostrar ícone na bandeja, Minimizar para bandeja, Fechar para bandeja, Iniciar com o sistema (XDG autostart), Iniciar em segundo plano (oculto), Restaurar wallpapers ao iniciar, instância única (info).
  2. **Pausa e Energia**: pausa em fullscreen + apps permitidos/ignorados, pausa em maximizado, pausa na bateria, FPS na bateria, pausa por inatividade (segundos, 0 = desligado), pausa na sessão bloqueada, restaurar em hotplug, auto-restart.
  3. **Áudio e Visualizador**: dispositivo de saída, volume padrão, mudo global, silenciar quando outro app tocar (`automuteOthers`), desativar processamento de áudio, ganho do visualizador (`audioSensitivity`).
  4. **Motor e Renderização**: escolha Motor próprio vs Motor externo (com aviso de compatibilidade), caminho do `lwe-engine` e do motor externo, `assetsDir`, raízes Workshop, scaling padrão, limite de FPS global.
  5. **Transições e Tela**: transição padrão (lista com os 27 nomes + `none` + `random`), duração (ms), modo (`freeze`/`continue`).
- **Diálogo de Playlists**: criar/editar/excluir playlists, adicionar wallpapers da biblioteca (busca + duplo clique ou botão), ordenar/remover itens, modo Intervalo (minutos + shuffle) ou Horários/Dia-Noite (lista hora → wallpaper), transição própria opcional, botão Iniciar/Parar/Avançar.

## 7. Modelo e paginação (`WallpaperModel`)

- Pipeline interno: `m_projects` → `m_filtered` (índices filtrados e ordenados) → `m_visible` (fatia da página atual).
- Propriedades QML: `page` (1-based, clamped `[1, pageCount]`), `pageSize` (>=1), `pageCount` (`max(1, ceil(totalFiltered/pageSize))`), `totalFiltered`, `sortBy` (`"title"|"author"|"type"|"id"`), `sortAscending`, `tagFilter`.
- Mudança em `searchText`, `filterType`, `onlyFavorites`, `tagFilter`, `sortBy`, `sortAscending` ou `pageSize` reseta `page` para 1 e emite `paginationChanged` e `filtersChanged`.
- `setFavorites` com `onlyFavorites` reconstrói mantendo `page` válida (clamped a `pageCount`).
- `setActiveWallpapers(QMap<QString,QString>)` emite `dataChanged` com `ActiveOutputsRole` apenas nas linhas afetadas (ou visíveis inteiras, barato).
- Sinais: `filtersChanged`, `paginationChanged`, `sortChanged`.

## 8. Testes e limites honestos

- TDD para todos os módulos puros: `Config`, `Playlist`, `AutostartManager`, `SingleInstance`, `PauseRules` (fullscreen mode classification, bateria fps, maximized), `WallpaperModel` (paginação, reset de página, sorting, tags, active badges), `PkgArchive` (PKGV em 0 e 4, bounds, path traversal rejeitado, roundtrip sintético + leitura real de um `.pkg` da Workshop em modo read-only), `TexDecoder` (headers `TEXB0003`/`TEXB0004`, LZ4, RGBA8/RG8/R8, blocos DXT1/DXT3/DXT5 sintéticos conhecidos, crop de mip, PNG embutido, MP4 `ftyp`, `TEXS`), `SceneLoader`/`SceneScript` (bindings `user`, `origin` Y-up, scripts com `createScriptProperties` e `update(value)`, fallback em erro de script), `WallpaperProperties` defaults por path (bug fix).
- Integração: smoke offscreen do app GUI, `--doctor`, teste de render do `lwe-engine` em modo `--window` offscreen/windowed com `grabWindow` para Vídeo, Web, Imagem e Scene real de teste (em `/tmp/opencode` ou Workshop read-only), sem alterar o wallpaper ativo do desktop.
- Paridade parcial documentada explicitamente (não vendemos 100% de Scene 3D/skinned/puppets HLSL como pronto): o que for parcial ou não suportado é listado em `docs/architecture.md` e `docs/roadmap.md` com precisão.
