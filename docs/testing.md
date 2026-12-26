# Testes

## Testes unitários
`QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure`
Cobre: protocolo de controle (compatível com o motor), sanitização de chave, leitura de propriedades, round-trip de config, scanner de workshop.

## Smoke atual
- Build: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)`
- Smoke offscreen (não aplica no desktop): `timeout 5 env QT_QPA_PLATFORM=offscreen ./build/linux-wallpaper-engine`
  - Esperado: carrega config/defaults, detecta binário do motor, escaneia Workshop e reporta contagem.

## Manual (seguro)
- Rodar app e usar "Aplicar wallpaper" com output vazio (abre em janela, não substitui desktop).
- Para aplicar no desktop Wayland/Hyprland: informar output (ex.: `DP-1`) após confirmar.

## A validar nas próximas fases
- Handoff via socket para instância existente.
- Multi-monitor (um processo por output).
- Hotplug/restart do compositor.
- Pausa em fullscreen/maximizado.
