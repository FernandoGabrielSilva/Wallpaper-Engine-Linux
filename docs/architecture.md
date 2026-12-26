# Arquitetura (fundação)

## Princípio
Não reescrever o motor. O `linux-wallpaperengine` (AzPepoze) é o runtime de renderização; este app fornece GUI, orquestração e integração de desktop.

## Módulos
- `src/core/`: config (XDG), logging, paths, modelo de domínio (`WallpaperProject`).
- `src/steam/`: scanner read-only da Steam Workshop (indexa `project.json`/preview/tipo).
- `src/backend/`: adaptador do motor (monta args CLI), cliente do socket de controle (handoff JSON), processo por instância.
- `src/daemon/`: orquestrador (mapa output -> processo), aplica/para, recarrega config.
- `src/app/`: UI Qt Quick/QML (biblioteca com busca/filtros/favoritos, propriedades, seleção de output), modelos Qt. UI não fala com detalhes de render.

## Fluxo
1. Scanner lê Workshop (somente leitura) e produz `WallpaperProject`.
2. UI seleciona wallpaper, output e propriedades (lidas de `general.properties` em `project.json`).
3. Daemon tenta handoff via socket (`$XDG_RUNTIME_DIR/linux-wallpaperengine/<key>.sock`).
4. Se não há instância viva, inicia `linux-wallpaperengine` com `--screen-root/--layer/...`.

## Decisões
- 1 processo de render por monitor (isolamento/fidelidade ao motor atual).
- Steam Workshop nunca é modificada.
- Config do app separada da config do motor.
