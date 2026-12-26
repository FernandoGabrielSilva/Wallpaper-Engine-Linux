# Linux Wallpaper Engine (App)

Aplicativo desktop (fundação) para gerenciar e aplicar wallpapers compatíveis com Wallpaper Engine no Linux (Wayland/Hyprland), usando o motor `linux-wallpaperengine` (AzPepoze) como backend de renderização.

## Estado atual (Fase 2/3 - fundação + monitores/propriedades)

- GUI Qt 6 (Quick): biblioteca da Steam Workshop com busca, filtro por tipo, favoritos e preview.
- Detecção de monitores via `hyprctl monitors -j`, selector de output e "aplicar em todos".
- Editor de propriedades lido de `project.json` (`general.properties`) com persistência por wallpaper e envio ao motor (`--set-property`/handoff).
- Daemon em processo: gerencia instâncias por output e faz handoff via socket de controle do motor (protocolo JSON compatível com o engine).
- Scanner read-only da Steam Workshop (`.../steamapps/workshop/content/431960`).
- Config/log em XDG (`~/.config/linux-wallpaper-engine/config.json`).
- Testes unitários (`ctest`).

## Build (CachyOS/Arch)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
./build/linux-wallpaper-engine
ctest --test-dir build --output-on-failure
```

Dependências: Qt 6 (Core/Gui/Qml/Quick/QuickControls2/Network), CMake, compilador C++20.

## Backend de render

Por padrão o app procura o binário em:
`~/Aplicativos/linux-wallpaperengine-mpris/bin/release/linux-wallpaperengine`
ou `linux-wallpaperengine` no `PATH`. Configure em `~/.config/linux-wallpaper-engine/config.json`.

O projeto-base auditado fica em `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (não modificado).

## Autostart

Arquivos prontos (não instalados automaticamente):
- `install/linux-wallpaper-engine.desktop` (XDG autostart)
- `install/linux-wallpaper-engine.service` (systemd --user; defina `%PREFIX%` para o prefixo instalado)

Com `LWE_AUTOSTART=1`, o app restaura os wallpapers salvos por monitor durante a inicialização.
