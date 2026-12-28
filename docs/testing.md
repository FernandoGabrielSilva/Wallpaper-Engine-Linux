# Testes

## Testes unitários
`QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
Cobre: protocolo de controle (compatível com o motor), handoff JSON, sanitização de chave, leitura de propriedades, cores, avaliação de condições, filtros do modelo, round-trip de config, parser de `libraryfolders.vdf`, scanner de workshop, parsers de Hyprland/wlr-randr/sway/xrandr, validação de settings, favoritos e histórico.

Configuração de teste isolada via `LWE_CONFIG_FILE`; `HYPRLAND_INSTANCE_SIGNATURE` é limpo para não tocar no IPC real.

## Smoke offscreen (não aplica no desktop)
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
timeout 5 env QT_QPA_PLATFORM=offscreen LWE_CONFIG_FILE=/tmp/opencode/lwe-smoke.json ./build/linux-wallpaper-engine
```
Esperado: carrega config/defaults, detecta binário do motor, detecta outputs, conecta ao socket de eventos do Hyprland (quando disponível), escaneia Workshop e abre a UI sem erros QML.

## Diagnóstico
`./build/linux-wallpaper-engine --doctor` verifica motor, assets, raízes da Workshop, socket de controle, config, `WAYLAND_DISPLAY` e socket de eventos do Hyprland (somente leitura).
`./build/linux-wallpaper-engine --list-monitors` imprime os outputs detectados.

## Smoke headless / CLI
```bash
timeout 5 env QT_QPA_PLATFORM=offscreen ./build/linux-wallpaper-engine \
  --headless --config /tmp/opencode/lwe-cli.json \
  --apply /caminho/do/wallpaper
```
Aplica em janela (output vazio), sem substituir o desktop.

## Manual (seguro)
- Rodar app e usar "Aplicar wallpaper" com output vazio (abre em janela, não substitui desktop).
- Handoff e `SIGSTOP/SIGCONT` validados em janela com wallpaper real da Workshop (`3499682719`).
- Para aplicar no desktop Wayland/Hyprland: informar output (ex.: `HDMI-A-1`) após confirmar explicitamente.

## Validação no desktop real (2026-12-28, HDMI-A-1)
- Apply headless em layer-shell: engine sobe como filho do daemon, socket `HDMI-A-1-background.sock` criado.
- Handoff entre instâncias: segunda instância troca o wallpaper in-place no mesmo pid do engine.
- Pausa em fullscreen: com a GUI em fullscreen via `hyprctl dispatch 'hl.dsp.window.fullscreen({mode="fullscreen", action="toggle"})'` (Hyprland ≥0.55 usa dispatch Lua), o engine vai para `T` (SIGSTOP) com log `paused (fullscreen on HDMI-A-1)` e volta para `S` ao sair do fullscreen.
- `SIGTERM` no daemon (como o systemd faria): app sai graciosamente e o destructor para o engine — sem órfãos.
- Observação: spawn novo do wallpaper `2134765860` crasha o motor-base (exit 6); via handoff ele funciona. Limitação herdada do motor, não do app.

## A validar nas próximas fases
- Hotplug/restart do compositor no desktop real.
- Paridade scene/web/video (limitações herdadas do motor-base).
