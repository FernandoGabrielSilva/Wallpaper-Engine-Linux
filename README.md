# Linux Wallpaper Engine (App)

Aplicativo desktop para gerenciar e aplicar wallpapers compatíveis com Wallpaper Engine no Linux (Wayland/Hyprland), usando o motor `linux-wallpaperengine` (AzPepoze) como backend de renderização.

## Estado atual

- GUI Qt 6 (Quick): biblioteca da Steam Workshop com busca, filtro por tipo, favoritos, histórico e preview.
- Detecção de monitores via `hyprctl`, `wlr-randr`, `swaymsg` ou `xrandr`; seletor de output e "aplicar em todos".
- Editor de propriedades lido de `project.json` (`general.properties`): condições, cores, sliders, booleanos e combos, com persistência, envio ao motor e sincronização live (`--set-property`/handoff).
- Painel de configurações gerais (binário do motor, assets, raízes da Workshop, scaling, FPS, áudio, transições, pausa, hotplug, restart).
- Pausa em fullscreen via socket de eventos do Hyprland (`SIGSTOP/SIGCONT` no processo gerenciado), apenas no monitor da janela em fullscreen quando o id do monitor é conhecido.
- Hotplug de outputs, reconexão após restart do compositor e restart limitado do engine em caso de crash.
- Daemon em processo: gerencia instâncias por output e faz handoff via socket de controle do motor (protocolo JSON compatível).
- Scanner read-only da Steam Workshop, incluindo bibliotecas extras listadas em `libraryfolders.vdf`.
- Config em XDG (`~/.config/linux-wallpaper-engine/config.json`), sobrescrevível com `LWE_CONFIG_FILE` ou `--config`.
- Testes unitários (`ctest`).

## Build (CachyOS/Arch)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
./build/linux-wallpaper-engine
```

Dependências: Qt 6 (Core/Gui/Qml/Quick/QuickControls2/Network/Test), CMake, compilador C++20.

## CLI

```bash
./build/linux-wallpaper-engine --help
./build/linux-wallpaper-engine --autostart          # restaura wallpapers salvos por monitor
./build/linux-wallpaper-engine --headless --autostart  # daemon sem janela
./build/linux-wallpaper-engine --apply /caminho/do/wallpaper --output HDMI-A-1
./build/linux-wallpaper-engine --doctor          # verifica motor, Workshop e integração Hyprland
./build/linux-wallpaper-engine --list-monitors   # lista outputs detectados
```

Sem `--output`, `--apply` abre em janela (não altera o desktop).

## Instalação / autostart

Instalação para o usuário atual (sem tocar no motor-base ou Steam):

```bash
./install/install.sh --user --autostart
```

Ou via staging/PKGBUILD (Arch/CachyOS):

```bash
./install/install.sh --prefix /usr --destdir /tmp/lwe-stage
cd install && makepkg -si
```

- `install/linux-wallpaper-engine.desktop`: entrada de aplicativo e opção de autostart XDG.
- `install/linux-wallpaper-engine.service`: unidade `systemd --user` que inicia com `LWE_AUTOSTART=1` (o script substitui `%PREFIX%`).
- `--autostart` habilita o serviço `systemd --user`; sem essa flag, nada é habilitado automaticamente.

## Backend de render

Por padrão o app procura o binário em:
`~/Aplicativos/linux-wallpaperengine-mpris/bin/release/linux-wallpaperengine`
ou `linux-wallpaperengine` no `PATH`. Configure pelo painel de configurações ou em `config.json`.

O projeto-base auditado fica em `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (não modificado).

## Limitações conhecidas
- Pausa em fullscreen depende do Hyprland e só afeta processos iniciados pelo app (instâncias externas via handoff não têm comando de pausa no motor-base).
- Detecção de outputs em sway/wlr-randr/xrandr foi implementada por parsers, mas validada apenas em testes unitários (ambiente local é Hyprland).
- Hotplug de monitores ainda não foi validado com troca física de saída (parsers e lógica cobertos por testes).
- Alguns wallpapers crasham o motor-base em spawn novo (ex.: `2134765860` em 2026-12-28), embora funcionem via handoff; limitação herdada do motor.
- `condition`/`group` são avaliados para visibilidade no editor; paridade total de renderização scene/web/video depende do motor-base.
