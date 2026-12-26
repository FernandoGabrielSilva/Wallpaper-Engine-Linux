# Testes

## Testes unitários
`QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
Cobre: protocolo de controle (compatível com o motor), sanitização de chave, leitura de propriedades, round-trip de config, scanner de workshop, parsers de Hyprland/wlr-randr/sway/xrandr, validação de settings e favoritos.

Configuração de teste isolada via `LWE_CONFIG_FILE`; `HYPRLAND_INSTANCE_SIGNATURE` é limpo para não tocar no IPC real.

## Smoke offscreen (não aplica no desktop)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
timeout 5 env QT_QPA_PLATFORM=offscreen LWE_CONFIG_FILE=/tmp/opencode/lwe-smoke.json ./build/linux-wallpaper-engine
```
Esperado: carrega config/defaults, detecta binário do motor, detecta outputs, conecta ao socket de eventos do Hyprland (quando disponível) e escaneia Workshop.

## Manual (seguro)
- Rodar app e usar "Aplicar wallpaper" com output vazio (abre em janela, não substitui desktop).
- Handoff e `SIGSTOP/SIGCONT` validados em janela com wallpaper real da Workshop (`3499682719`).
- Para aplicar no desktop Wayland/Hyprland: informar output (ex.: `HDMI-A-1`) após confirmar explicitamente.

## A validar nas próximas fases
- Multi-monitor real (um processo por output) e hotplug/restart do compositor.
- Pausa em fullscreen no desktop real com wallpaper em layer-shell.
- Paridade scene/web/video (limitações herdadas do motor-base).
