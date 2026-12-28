# Arquitetura (fundação)

## Princípio
Não reescrever o motor. O `linux-wallpaperengine` (AzPepoze) é o runtime de renderização; este app fornece GUI, orquestração e integração de desktop.

## Módulos
- `src/core/`: config (XDG), logging, paths (inclui `libraryfolders.vdf`), modelo de domínio (`WallpaperProject`), leitura/condições de propriedades (`WallpaperProperties`), detecção de outputs (`Monitor`), IPC de eventos do Hyprland (`HyprlandIpc`).
- `src/steam/`: scanner read-only da Steam Workshop (indexa `project.json`/preview/tipo).
- `src/backend/`: adaptador do motor (monta args CLI), cliente do socket de controle (handoff JSON), processo por instância (`WallpaperProcess`, pause via `SIGSTOP/SIGCONT`).
- `src/daemon/`: orquestrador (mapa output -> processo), aplica/para, settings, favoritos, histórico, pausa em fullscreen, recarrega config. Fonte única de verdade da config.
- `src/app/`: UI Qt Quick/QML (biblioteca com busca/filtros/favoritos implementados em `WallpaperModel`, diálogos de propriedades/configurações/recentes, seleção de output, pausa manual), modelos Qt e CLI (`--autostart`, `--headless`, `--apply`, `--config`, `--doctor`, `--list-monitors`). UI não fala com detalhes de render.
- `install/`: script de instalação (`install.sh`), desktop entry, unidade `systemd --user` e `PKGBUILD`.

## Fluxo
1. Scanner lê Workshop (somente leitura) e produz `WallpaperProject`.
2. UI seleciona wallpaper, output e propriedades (lidas de `general.properties` em `project.json`).
3. Daemon tenta handoff via socket (`$XDG_RUNTIME_DIR/linux-wallpaperengine/<key>.sock`, protocolo JSON do motor).
4. Se não há instância viva, inicia `linux-wallpaperengine` com `--screen-root/--layer/...`.
5. `HyprlandIpc` observa `.socket2.sock`; eventos `fullscreen` e `monitoradded/removed` acionam pausa e redetecção de outputs.

## Decisões
- 1 processo de render por monitor (isolamento/fidelidade ao motor atual).
- Steam Workshop nunca é modificada.
- Config do app separada da config do motor (`LWE_CONFIG_FILE` permite isolar).
- Pausa em fullscreen usa `SIGSTOP/SIGCONT` apenas em processos gerenciados; o protocolo de controle do motor-base não tem comando de pausa, então instâncias externas (handoff) não podem ser pausadas.
- O daemon mantém o estado efetivo de pausa por slot (manual global, fullscreen global como fallback, ou fullscreen no output específico, resolvido pelo id de monitor do Hyprland) e reaplica esse estado ao aplicar um wallpaper.
