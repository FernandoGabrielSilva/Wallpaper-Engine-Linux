# Convenções

- C++20 + Qt 6 (Core/Gui/Qml/Quick). Build com CMake.
- Não modificar o motor-base em `/home/nandex/Aplicativos/linux-wallpaperengine-mpris`.
- Steam Workshop: leitura somente; nunca escrever/mover arquivos da workshop.
- UI desacoplada do render; UI fala com daemon/adaptador.
- Config em XDG (`~/.config/linux-wallpaper-engine/`); logs em stderr (futuro: arquivo).
- Erros explícitos; sem `except` vazio; validar paths/inputs de fronteira.
- Preferir soluções nativas Linux/Wayland; sem Electron.
