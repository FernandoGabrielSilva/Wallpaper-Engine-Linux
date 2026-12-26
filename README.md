# Linux Wallpaper Engine (App)

Aplicativo desktop para gerenciar e aplicar wallpapers compatíveis com Wallpaper Engine no Linux (Wayland/Hyprland), usando o motor `linux-wallpaperengine` (AzPepoze) como backend de renderização.

## Estado atual

- GUI Qt 6 (Quick): biblioteca da Steam Workshop com busca, filtro por tipo, favoritos, histórico e preview.
- Detecção de monitores via `hyprctl`, `wlr-randr`, `swaymsg` ou `xrandr`; seletor de output e "aplicar em todos".
- Editor de propriedades lido de `project.json` (`general.properties`) com persistência por wallpaper e envio ao motor (`--set-property`/handoff).
- Painel de configurações gerais (binário do motor, assets, raízes da Workshop, scaling, FPS, áudio, transições, pausa em fullscreen).
- Pausa em fullscreen via socket de eventos do Hyprland (`SIGSTOP/SIGCONT` no processo gerenciado).
- Daemon em processo: gerencia instâncias por output e faz handoff via socket de controle do motor (protocolo JSON compatível).
- Scanner read-only da Steam Workshop (`.../steamapps/workshop/content/431960`).
- Config em XDG (`~/.config/linux-wallpaper-engine/config.json`), sobrescrevível com `LWE_CONFIG_FILE`.
- Testes unitários (`ctest`).

## Build (CachyOS/Arch)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/linux-wallpaper-engine
```

Dependências: Qt 6 (Core/Gui/Qml/Quick/QuickControls2/Network/Test), CMake, compilador C++20.

## Backend de render

Por padrão o app procura o binário em:
`~/Aplicativos/linux-wallpaperengine-mpris/bin/release/linux-wallpaperengine`
ou `linux-wallpaperengine` no `PATH`. Configure pelo painel de configurações ou em `config.json`.

O projeto-base auditado fica em `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (não modificado).

## Autostart

Arquivos prontos (não instalados automaticamente):
- `install/linux-wallpaper-engine.desktop` (XDG autostart)
- `install/linux-wallpaper-engine.service` (systemd --user; defina `%PREFIX%` para o prefixo instalado)

Com `LWE_AUTOSTART=1`, o app restaura os wallpapers salvos por monitor durante a inicialização.

## Limitações conhecidas
- Pausa em fullscreen depende do Hyprland e só afeta processos iniciados pelo app (instâncias externas via handoff não têm comando de pausa no motor-base).
- Detecção de outputs em sway/wlr-randr/xrandr foi implementada por parsers, mas validada apenas em testes unitários (ambiente local é Hyprland).
- `condition`/`group` de propriedades e sincronização live sem reaplicar ainda não implementados.
