# Roadmap

## Fase 1 - Auditoria (concluída)
- Motor-base mapeado: `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (AzPepoze, commit `6c21d1e`).
- Capacidades: scene/video/web (parcial), Wayland layer-shell + X11, MPRIS, áudio, propriedades, transições, captura.
- Lacunas principais: GUI, biblioteca Steam completa, multi-monitor orquestrado, pausa inteligente, paridade scene/web/app.

## Fase 2 - Fundação (concluída)
- [x] Repo/app base Qt6 + CMake.
- [x] Config/log/paths XDG (override `LWE_CONFIG_FILE`/`--config` para testes).
- [x] Scanner Steam Workshop read-only (múltiplas bibliotecas via `libraryfolders.vdf`).
- [x] Adaptador do motor + handoff por socket + spawn por output.
- [x] UI Qt Quick funcional (biblioteca/preview/aplicar/parar).

## Fase 3/4 - Monitores, biblioteca e configurações (concluída)
- [x] Persistência de perfil por monitor (`monitors` no config.json).
- [x] Detecção de outputs: Hyprland (`hyprctl`), `wlr-randr`, `swaymsg`, `xrandr`; selector "aplicar em todos".
- [x] Leitura/edição de propriedades de `project.json` + persistência + repasse ao motor (inclusive sincronização live via handoff).
- [x] Avaliação de `condition`/`group`, editor de cores e exclusão de controles não editáveis.
- [x] Busca, filtro por tipo, favoritos persistidos e histórico de recentes.
- [x] Painel de configurações gerais (engine, assets, raízes, scaling, FPS, áudio, transições, pausa, hotplug, restart).
- [x] Pausa em fullscreen via socket de eventos do Hyprland (`SIGSTOP/SIGCONT` no processo gerenciado).
- [x] Hotplug de monitores, reconexão após restart do compositor e recuperação de crashes do engine.
- [x] Perfis por monitor (scaling/FPS/volume/mute por output) na UI e no config.
- [x] Pausa manual/por fullscreen (por monitor via id do Hyprland, com fallback global) e indicador de processos ativos.
- [x] CLI (`--autostart`, `--headless`, `--config`, `--apply`, `--output`, `--doctor`, `--list-monitors`), templates e script de instalação + PKGBUILD.

- [x] Política de recursos: pausa na bateria via sysfs (`pauseOnBattery`, poll de 5s em `/sys/class/power_supply`, raiz sobrescrevível com `LWE_POWER_SUPPLY_ROOT` para testes).
- [x] Pausa em fullscreen por aplicativo: lista opcional de classes (`pauseOnFullscreenApps`); vazia pausa para qualquer app.

## Próximas fases
- [x] Validação no desktop real (2026-12-28): layer-shell em `HDMI-A-1`, handoff entre instâncias, pausa em fullscreen por monitor e shutdown gracioso sem órfãos. Hotplug real ainda pendente.
- [ ] Throttling adicional de CPU/GPU além do limite de FPS por monitor.
- [ ] Paridade scene/web/video (limitações herdadas do motor-base; não modificar o motor).
- [ ] Pausa em instâncias externas (requer extensão do protocolo do motor-base).
