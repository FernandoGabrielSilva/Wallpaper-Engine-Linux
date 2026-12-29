# Auditoria de arquitetura (2026-12-29)

## 1) Estado real do código (auditado)

### Linguagens/módulos existentes
- **Rust:** inexistente antes desta auditoria. Nesta etapa foi criado um workspace Rust real (`Cargo.toml`, `crates/lwe-core`, `crates/lwe-cli`) que compila.
- **C++/Qt6 (principal):** todo o app atual.
  - `src/app/*`: UI Qt/QML + modelos (`WallpaperModel`, `PropertyModel`, tray, single-instance).
  - `src/daemon/*`: daemon de aplicação de wallpapers.
  - `src/backend/*`: `EngineBackend` + `WallpaperProcess` + `ControlClient`.
  - `src/core/*`: config, paths, scanner Steam Workshop, pkg/tex readers, resolver, pause rules, playlist, autostart, monitor/hyprland.
  - `src/engine/*`: motor nativo C++/Qt (`lwe-engine`) com QML (`EngineRoot.qml`), scene loader simples, tex/pkg/web/audio/mpris/control.
  - `src/wayland/*`: plugin `lwe-layer-shell` (Qt Wayland shell integration).

### O que realmente funciona (confirmado por build/testes)
- Build C++/Qt compila.
- `ctest` offscreen: 11/11 testes passam (core/pkg/tex/scene/script/web/shader/audio-mpris/control/render-logic/layer-shell).
- Biblioteca/scan Steam Workshop (C++ scanner) encontra projetos.
- Paginação/filtro/sort no model (corrigido no binding QML).
- Daemon aplica wallpaper por processo de engine, com socket de controle.
- Motor nativo C++ (`lwe-engine`) renderiza **image/video/web** e cena **estática simples** (camadas de imagem) em janela/offscreen.
- Pkg `.pkg` é materializado em cache (sem tocar Workshop).
- TEX subset decodifica alguns formatos (RGBA8/RG8/R8/LZ4/DXT1/5 etc.) mas falha em layouts TEXB não suportados.
- MPRIS via QtDBus (metadata/status) e áudio PulseAudio+FFT (base) existem.
- Layer-shell plugin existe; smoke de compositor isolado completo ainda pendente.

### O que é incompleto/simulado/parcial
- **Núcleo principal não é Rust** (ainda C++/Qt).
- **Motor gráfico “próprio” completo não existe**: o `lwe-engine` atual é um renderer QML simples, não um motor de cena WE completo.
- **Dependência de engine externa ainda existe como opção**: `EngineBackend` suporta `renderEngine=external` e `engine_binary` (linux-wallpaperengine). O default foi mudado para `native`, mas a arquitetura ainda tem caminho externo.
- **Scene WE completo não suportado**: sem partículas, keyframes/animação runtime completa, efeitos por camada/composição, blend, parallax/câmera, shaders WE completos, puppet/3D/skinning/HLSL.
- **Bunk renderiza preto/incompleto** no motor nativo atual (ver seção Bunk).
- UI é funcional, mas não tem paridade visual/produto final do WE.

## 2) Chamadas/dependências externas relevantes
- `src/backend/EngineBackend.cpp`: resolve binário nativo `lwe-engine` ou externo `engine_binary`; monta args para ambos.
- `src/backend/WallpaperProcess.cpp`: lança processo, faz handoff/switch por socket; fallback SIGSTOP/SIGCONT só para processo próprio.
- `src/daemon/WallpaperDaemon.cpp`: usa `EngineBackend`/`ControlClient` para aplicar/sincronizar propriedades.
- Config padrão/usuário pode apontar `engine_binary` para fork externo (`~/.config/linux-wallpaper-engine/config.json`).

## 3) Caso de teste obrigatório: Bunk

- Projeto: `/home/nandex/.local/share/Steam/steamapps/workshop/content/431960/2134765860`
- `project.json`: title=`Bunk`, type=`scene`, file=`scene.json`, preview=`preview.gif`.
- Estrutura real: `project.json`, `preview.gif`, `scene.pkg` (não há `scene.json` solto).
- Inspeção Rust (`lwe-cli inspect`): `PKGV0022`, 93 entries, contém `scene.json`, models, materials `.tex`, masks, shaders, partículas, e muitos efeitos (inclusive workshop effects: `Simple_Audio_Bars`, `audio_ring`, `contrast_based_sharpness`, `blendgradient`, etc.).

### Por que fica preto/incompleto hoje
1. **O projeto é Scene `.pkg` com pipeline de efeitos**, não imagem/vídeo simples.
2. O `scene.json` (materializado em cache) tem 42 objetos; muitos são `fullscreenlayer/solidlayer/composelayer`, com visibilidade condicionada por `user properties`.
3. Quase todos os objetos visíveis usam **effects** (blur/blend/colorkey/opacity/perspective/shake/vhs/waterwaves/audio responsive etc.). O renderer nativo atual ignora efeitos.
4. Alguns `.tex` do Bunk falham no decoder atual: `unsupported TEXB layout` (ex.: `download (2) (1)_waifu2x_art_noise3_scale_tta_1.tex`). Outros decodificam.
5. O renderer atual só desenha camadas de imagem estáticas; não compõe passes/effects/masks/util-layers/particles/text.
6. Resultado observado em teste do `lwe-engine --window` (offscreen, sem tocar desktop): pkg materializa, carrega 8 camadas de imagem, mas falha decode de alguns TEX e não aplica efeitos — portanto não reproduz Bunk corretamente.

### Conclusão Bunk
- Falha **não** deve ser mascarada com tela preta/mensagem genérica.
- O próximo passo técnico correto é: parser Rust de pkg/scene/material/model/effect + render graph básico (image layer + solid/composite/fullscreen + blend/opacity) + decoder TEX completo para os layouts do Bunk.

## 4) Arquitetura desejada (alvo)

- Rust core (`lwe-core`): projeto/scan/config/propriedades/pkg/tex/scene graph/resource graph.
- Rust renderer (`lwe-render`/`lwe-engine-rs`): wgpu backend, scene renderer, video/web integration adapters, passes de efeitos.
- UI: manter UI existente temporariamente, mas desacoplar para consumir o core Rust (FFI/IPC/CLI JSON) e depois redesenhar.
- Sem binário externo como motor principal; backends externos só referência/diagnóstico.

## 5) Entregue nesta etapa (real)
- Auditoria técnica honesta.
- Workspace Rust compilando: `Cargo.toml`, `crates/lwe-core`, `crates/lwe-cli`.
- `lwe-cli inspect` lê project.json e inspeciona `.pkg` real (testado com Bunk: PKGV0022, 93 entries).
- Diagnóstico concreto do Bunk (efeitos + TEXB não suportado + util layers).

## 6) Não concluído (honesto)
- Motor gráfico Rust/wgpu completo.
- Render real de Bunk.
- Remoção total do caminho externo C++/linux-wallpaperengine.
- Redesign completo da UI.
- Paridade de cena/efeitos/partículas/shaders WE.
