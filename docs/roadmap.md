# Roadmap

## Fase 1 - Auditoria (concluída)
- Motor-base mapeado: `/home/nandex/Aplicativos/linux-wallpaperengine-mpris` (AzPepoze, commit `6c21d1e`).
- Capacidades: scene/video/web (parcial), Wayland layer-shell + X11, MPRIS, áudio, propriedades, transições, captura.
- Lacunas principais: GUI, biblioteca Steam completa, multi-monitor orquestrado, pausa inteligente, paridade scene/web/app.

## Fase 2 - Fundação (em andamento, este commit)
- [x] Repo/app base Qt6 + CMake.
- [x] Config/log/paths XDG.
- [x] Scanner Steam Workshop read-only.
- [x] Adaptador do motor + handoff por socket + spawn por output.
- [x] UI mínima funcional (lista/preview/aplicar/parar).
- [x] Persistência de perfil por monitor (`monitors` no config.json).
- [x] Detecção de outputs via Hyprland (`hyprctl monitors -j`) + selector "aplicar em todos".
- [x] Leitura/edição de propriedades de `project.json` + persistência + repasse ao motor.
- [x] Busca, filtro por tipo, favoritos persistidos.
- [x] Testes unitários de protocolo de controle/config/propriedades/scanner.
- [ ] Serviço user/systemd + restauração automática na inicialização.
- [ ] Detecção de outputs em outros compositores (sway/wlr-randr/xrandr).

## Fase 3 - Integração gráfica/monitores
- Gerenciar outputs reais, aplicar por monitor, recovery/hotplug.

## Fase 4 - Biblioteca
- Metadados ricos, filtros/busca/favoritos/histórico, libs Steam adicionais, cache.

## Fase 5 - UI completa
- Página do wallpaper, editor de propriedades, configurações, UX polida.

## Fase 6 - Fidelidade
- Propriedades live completas, gaps scene/web/video, testes por wallpaper real.

## Fase 7 - Produto
- Pausa fullscreen/jogo, limites de recursos, empacotamento Arch, docs finais.
