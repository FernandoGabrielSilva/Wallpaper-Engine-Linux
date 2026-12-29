# Auditoria técnica — Linux Wallpaper Engine

Data: 2026-12-29  
Escopo: auditoria read-only do ambiente real, da instalação original do Wallpaper Engine (Steam), do motor-base AzPepoze e do estado atual deste repositório. Nenhum arquivo da Steam/Workshop, nenhum wallpaper ativo do desktop e nenhum arquivo do motor-base foram modificados.

## 1. Ambiente real auditado

- SO: CachyOS Linux (Arch rolling), kernel `7.4.0-5-cachyos`.
- Sessão: Wayland (`wayland-1`), Hyprland `0.57.2` (`v0.57.2`, commit `11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947`), `XDG_CURRENT_DESKTOP=Hyprland`.
- GPU: NVIDIA GeForce RTX 2060 Rev. A (TU106). Também há hardware não-NVIDIA no sistema (NVMe etc.); a aplicação não deve assumir NVIDIA.
- Toolchains disponíveis: `rustc 1.101.0` / `cargo 1.101.0`, `python 3.14.10`, `node 26.15.0`, `cmake 4.5.2`, `ninja 1.13.2`, `gcc` toolchain do sistema, `pkg-config`, `wayland-scanner 1.26.0`.
- Multimídia/gráficos disponíveis: `ffmpeg n9.1`, GStreamer `1.28.10`, Qt 6 (qmake6), Qt WebEngine/Quick/Multimedia presentes no sistema (confirmados também por módulos QML em `/usr/lib/qt6/qml` durante investigação anterior).
- Empacotamento no repo: `install/install.sh`, `install/PKGBUILD`, `.desktop`, unit `systemd --user`. Não há workflows GitHub Actions (`.github/workflows/` ausente).

## 2. Instalação original (Steam) — referência read-only

Detectada em `~/.local/share/Steam` (`libraryfolders.vdf` presente).

- Workshop Wallpaper Engine (`appid 431960`): `~/.local/share/Steam/steamapps/workshop/content/431960` com **250 itens** instalados.
- Instalação do app original: `~/.local/share/Steam/steamapps/common/wallpaper_engine/`.
  - Diretórios observados: `assets/`, `projects/`, `distribution/`, `launcher.exe`, `installer.exe`, `ui/`, `locale/`, `thirdparty/`.
  - Binários/dlls observados (amostra): `wallpaper64.exe`/componentes de distribuição, `steam_api64.dll`, `d3dcompiler_47*.dll`, `FreeImage*`, `assimp-vc143-mt*.dll`, `onnxruntime.dll`, `CUESDK*.dll` etc. Isso confirma que o original é um produto Windows/DirectX com stack proprietário (não reaproveitável como runtime).
- Assets base do WE: `~/.local/share/Steam/steamapps/common/wallpaper_engine/assets` (útil como referência de materiais/efeitos; não copiar/distribuir).

### Amostra real da Workshop (250 projetos)

Contagem por tipo (`project.json`):

| Tipo (`project.json`) | Qtde | Extensão principal |
|---|---:|---|
| `scene` | 134 | `.json` (scene) |
| `video` | 65 | `.mp4` |
| `Scene` | 34 | `.json` (variação de caixa) |
| `None` | 8 | diretório/pacote sem tipo explícito |
| `Video` | 7 | `.mp4` |
| `web` | 2 | `.html` |

Observações:
- Não há `application` na amostra local; o formato existe no ecossistema WE, mas WE 2.9 removeu por segurança. **Decisão:** não suportar wallpapers `Application`.
- Muitos `scene` usam `scene.pkg` (amostra: `1506331299`, magic `PKGV`, versão `0001`, 13 entradas) e `project.json` externo.
- Propriedades reais aparecem em `general.properties` no `project.json` (confirmado por inspeção de itens reais); bindings `user`/scripts aparecem dentro de `scene.json` empacotado.

## 3. Motor-base existente (AzPepoze) — referência read-only

Local: `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (não modificado).  
Origem: `https://github.com/AzPepoze/linux-wallpaperengine.git`.  
HEAD auditado: `6c21d1e` (Merge pull request #31 from AzPepoze/dev).

Estrutura observada: `src/app`, `src/wallpaper`, `src/ui`, `src/capture`, `src/shared`; binário release presente (`linux-wallpaperengine` + libs `libmpris.so`, `libwayland.so`, `libx11.so`).

Capacidades herdadas (confirmadas por código/docs do projeto e uso real anterior):
- Render scene/video/web parcial; Wayland layer-shell + X11; MPRIS; áudio; propriedades; transições; captura.
- Protocolo de controle por socket JSON (usado pelo app atual para handoff/propriedades/volume/fps/scaling).
- Limitações herdadas: alguns wallpapers crasham em spawn novo (ex.: `2134765860`), instâncias externas não têm pausa por comando no protocolo atual, paridade scene/web incompleta.

## 4. Estado atual deste repositório

Repo: `linux-wallpaper-engine` (Qt 6 / C++20 / CMake), commits recentes em `main` (`df6faf6`, `3c5bfe4` ...). Build e testes passam localmente:

- `cmake --build build -j$(nproc)`: OK.
- `QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`: **1/1 PASS** (`core`, 0.44s).

Funcionalidades já implementadas (código + testes):
- GUI Qt Quick (biblioteca Workshop, busca/filtro/favoritos/histórico/preview).
- Detecção de monitores (`hyprctl`/`wlr-randr`/`swaymsg`/`xrandr`).
- Aplicar por output / todos / janela de teste (seguro).
- Propriedades de `project.json` (`general.properties`) com condições/cores/sliders/bools/combos, persistência e sync live.
- Daemon por output, handoff por socket, pausa fullscreen (Hyprland), pausa por app maximizado/fullscreen filtrável, pausa em bateria, FPS/volume/mute/scaling/transição.
- CLI: `--autostart`, `--headless`, `--apply`, `--output`, `--config`, `--doctor`, `--list-monitors`.
- Instalação: script user/prefix/destdir, `.desktop`, unit `systemd --user`, PKGBUILD.
- Testes unitários QtTest (`tests/CoreTests.cpp`) e smoke offscreen.

Lacunas reais (confirmadas):
- Sem motor gráfico próprio: depende do binário externo AzPepoze.
- Sem tray/instância única/autostart XDG gerenciado pela UI.
- Sem paginação real da biblioteca (carrega tudo na lista).
- Sem playlists/slideshow, quick effects, áudio-FFT/MPRIS próprio, controle de camadas de cena.
- Sem CI GitHub Actions, sem AppImage/DEB/RPM publicados, sem `.SRCINFO`/AUR publicados.
- Paridade scene/web limitada ao motor-base; sem parser próprio de `.pkg`/`.tex`/`scene.json`.

Trabalho em andamento já especificado (não commitado): `docs/superpowers/specs/2026-12-29-native-engine-and-shell-design.md` e `protocols/wlr-layer-shell-unstable-v1.xml` descrevem um motor próprio `lwe-engine` + plugin Wayland `lwe-layer-shell` + tray/autostart/paginação/playlists/efeitos, com plano a ser materializado.

## 5. Comparação de tecnologias (decisão arquitetural)

### Rust
- **Prós:** segurança de memória, ótimo para parsers binários (`.pkg`/`.tex`), CLI/ferramentas, crates de mídia/Wayland, distribuição estática parcial, bom para serviço/core novo.
- **Contras:** reescrever a UI Qt/QML e integração QtWebEngine/QtMultimedia/Wayland shell do zero tem custo alto; ecossistema de UI desktop madura equivalente ao Qt Quick ainda exige trade-offs (iced/egui/Slint não substituem 1:1 o stack atual); perderia o código/testes já validados.
- **Melhor uso aqui:** novos componentes isolados (parsers, validador, CLI de diagnóstico, indexador, futuro serviço) via crate com FFI C ABI.

### C++ (Qt 6) — estado atual
- **Prós:** já funciona e está testado; integração natural com Qt Quick, Qt Multimedia (ffmpeg), Qt WebEngine, Qt Wayland private shell, DBus, QML; menor risco de regressão.
- **Contras:** segurança de memória menor que Rust; requer disciplina em parsing binário (bounds checks, limites de tamanho, sanitização de paths — já previstos na spec).

### Python
- **Prós:** automação, scripts de auditoria/conversão, geração de fixtures, CI glue.
- **Contras:** inadequado para motor de renderização/daemon de baixa latência.

### Decisão recomendada (híbrida, incremental)

1. **Não reescrever tudo.** Manter o app/daemon/UI Qt 6 C++ que já entrega valor.
2. **Motor próprio `lwe-engine` (C++/Qt 6)** como runtime padrão, conforme spec existente: aproveita QtWebEngine/QtMultimedia/Qt Quick/Wayland private APIs já validadas no sistema. O motor externo AzPepoze permanece como backend opcional de compatibilidade.
3. **Isolar parsers/formatos atrás de interfaces estáveis** (`PkgArchive`, `TexDecoder`, `SceneLoader`, `PlaylistScheduler`, etc.) com testes fortes — isso habilita portar esses módulos para Rust (crate `lwe-formats` via FFI C) sem reescrever UI/daemon.
4. **Rust para novos componentes sem UI** quando o ganho for claro: ex. `lwe-audit`/`lwe-pkg` CLI, indexador, validadores, ou reimplementação futura dos decoders binários. Python só para scripts de dev/CI.
5. **Integração desktop por adaptadores** (Wayland layer-shell / X11 / fallback janela), nunca acoplada ao Hyprland.

Essa decisão preserva o que funciona, reduz risco, e deixa caminho explícito para Rust onde ele agrega mais (segurança de parsing e ferramentas). Uma reescrita total para Rust só deve ocorrer após o motor próprio e os formatos estarem cobertos por testes/fixtures e com fronteiras FFI definidas.

## 6. Componentes reaproveitáveis legalmente

- **Reaproveitar/integrar:** este repo; motor AzPepoze como processo externo opcional (GPLv2 do upstream — respeitar licença, não embutir código proprietário); bibliotecas do sistema (Qt, FFmpeg/GStreamer, Mesa/Vulkan, PipeWire, libwayland, fftw3, lz4).
- **Referência (não copiar código proprietário):** instalação Steam/WE original, assets originais, comportamento observado; docs públicas do Wallpaper Engine.
- **Implementar próprio:** `lwe-layer-shell` (protocolo wlr-layer-shell MIT), `PkgArchive`, `TexDecoder`, `SceneLoader/SceneScript`, `WebLocalServer`/shim JS, `AudioSpectrum`, `MprisMonitor`, UI/tray/autostart/instância única/playlists/efeitos.

## 7. Lacunas para “alternativa completa”

- Motor próprio com paridade prática para video/web/scene 2D (prioridade máxima).
- Formatos: `.pkg`, `.tex` (BC/LZ4/sprites/mp4 embutido), `scene.json` (camadas/animações/partículas/scripts básicos).
- UI produto: tray, autostart, instância única, paginação, playlists, quick effects, camadas.
- Wayland genérico (layer-shell) + X11 fallback; teste fora do Hyprland.
- CI/CD: GitHub Actions (lint/build/test), AppImage, DEB, RPM, Arch/PKGBUILD, checksums, releases, depois AUR/.SRCINFO.
- Compatibilidade multi-GPU (NVIDIA/AMD/Intel) e fallback sem aceleração.
- Segurança: sem root, sandbox WebEngine, validação de paths/ranges, sem executar `Application` wallpapers.

## 8. Próximos passos imediatos (seguros)

1. Materializar o plano de implementação do motor próprio (spec já existe) e executar incrementalmente com TDD.
2. Criar CI GitHub Actions (build + ctest offscreen) antes de empacotar.
3. Adicionar matriz de compatibilidade (`COMPATIBILITY.md`) e manter por tipo/recurso.
4. Empacotar AppImage/DEB/RPM/Arch de forma reproduzível após o motor próprio estabilizar.
5. Validar em compositor Wayland não-Hyprland e sessão X11.

## 9. Limites desta auditoria

- Não foi feita engenharia reversa proibida; análise baseada em estrutura de arquivos observável, docs públicas e comportamento.
- Não foi testada troca física de monitor (hotplug real) nesta execução.
- A amostra Workshop é do ambiente local (250 itens); compatibilidade global exigirá corpus de testes maior.
- O repositório upstream `linux-wallpaperengine/linux-wallpaperengine` citado pelo usuário não foi clonado/auditado localmente nesta execução (o motor-base local auditado é o fork AzPepoze em uso).
