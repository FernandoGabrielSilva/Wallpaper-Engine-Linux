# Roadmap

## Fase 1 - Auditoria (concluída)
- Motor-base mapeado: `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (AzPepoze, commit `6c21d1e`).
- Capacidades: scene/video/web (parcial), Wayland layer-shell + X11, MPRIS, áudio, propriedades, transições, captura.
- Lacunas principais: GUI, biblioteca Steam completa, multi-monitor orquestrado, pausa inteligente, paridade scene/web/app.

## Fase 2 - Fundação (concluída)
- [x] Repo/app base Qt6 + CMake.
- [x] Config/log/paths XDG (override `LWE_CONFIG_FILE` para testes).
- [x] Scanner Steam Workshop read-only.
- [x] Adaptador do motor + handoff por socket + spawn por output.
- [x] UI mínima funcional (lista/preview/aplicar/parar).

## Fase 3/4 - Monitores, biblioteca e configurações (concluída)
- [x] Persistência de perfil por monitor (`monitors` no config.json).
- [x] Detecção de outputs: Hyprland (`hyprctl`), `wlr-randr`, `swaymsg`, `xrandr`; selector "aplicar em todos".
- [x] Leitura/edição de propriedades de `project.json` + persistência + repasse ao motor.
- [x] Busca, filtro por tipo, favoritos persistidos e histórico de recentes.
- [x] Painel de configurações gerais (engine, assets, roots, scaling, FPS, áudio, transições, pausa).
- [x] Pausa em fullscreen via socket de eventos do Hyprland (`SIGSTOP/SIGCONT` no processo gerenciado).
- [x] Templates de autostart (`.desktop`, `systemd --user`) + `LWE_AUTOSTART=1`.
- [x] Testes unitários (protocolo, config, propriedades, parsers de monitor, settings).

## Próximas fases
- [ ] Hotplug/restart do compositor com recuperação de outputs e reaplicação.
- [ ] Paridade scene/web/video (limitações herdadas do motor-base).
- [ ] Gerenciamento de múltiplas bibliotecas Steam (steamapps extras) e cache de metadados.
- [ ] Editor de propriedades completo (`condition`/`group`, sincronização live sem reaplicar).
- [ ] Pausa em instâncias externas (requer extensão do protocolo do motor) e políticas por app.
- [ ] Empacotamento Arch (PKGBUILD) e instalação automatizada do serviço.
