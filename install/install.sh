#!/usr/bin/env bash
# Installs the Linux Wallpaper Engine app without touching Steam or the base motor.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BINARY="$ROOT_DIR/build/linux-wallpaper-engine"
ENGINE_BINARY="$ROOT_DIR/build/lwe-engine"
LAYER_PLUGIN="$ROOT_DIR/build/plugins/wayland-shell-integration/liblwe-layer-shell.so"

MODE="user"
PREFIX="${HOME}/.local"
DESTDIR=""
AUTOSTART=0
UNINSTALL=0

usage() {
    cat <<'EOF'
Usage: install.sh [--user | --prefix DIR] [--destdir DIR] [--binary PATH] [--autostart] [--uninstall]

  --user          Install into ~/.local and ~/.config/systemd/user (default)
  --prefix DIR    Install into DIR/bin, DIR/share/applications, DIR/lib/systemd/user
  --destdir DIR   Stage installation under DIR (for packaging)
  --binary PATH   Path to the built executable (default: build/linux-wallpaper-engine)
  --autostart     Enable the systemd --user service after installing
  --uninstall     Remove installed files and disable the service
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --user) MODE="user"; PREFIX="${HOME}/.local"; shift ;;
        --prefix) MODE="prefix"; PREFIX="${2:-}"; [[ -n "$PREFIX" ]] || { echo "--prefix requires a path" >&2; exit 2; }; shift 2 ;;
        --destdir) DESTDIR="${2:-}"; [[ -n "$DESTDIR" ]] || { echo "--destdir requires a path" >&2; exit 2; }; shift 2 ;;
        --binary) BINARY="${2:-}"; [[ -n "$BINARY" ]] || { echo "--binary requires a path" >&2; exit 2; }; shift 2 ;;
        --autostart) AUTOSTART=1; shift ;;
        --uninstall) UNINSTALL=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "Unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

install_user() {
    local bin_dir="$HOME/.local/bin"
    local app_dir="$HOME/.local/share/applications"
    local unit_dir="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user"
    local target_prefix="$HOME/.local"
    local target_service="$unit_dir/linux-wallpaper-engine.service"

    if [[ $UNINSTALL -eq 1 ]]; then
        systemctl --user disable --now linux-wallpaper-engine.service 2>/dev/null || true
        rm -f "$bin_dir/linux-wallpaper-engine" "$bin_dir/lwe-engine" "$app_dir/linux-wallpaper-engine.desktop" "$target_service" "$target_prefix/lib/qt6/plugins/wayland-shell-integration/liblwe-layer-shell.so"
        echo "Removed user installation."
        return
    fi

    [[ -x "$BINARY" ]] || { echo "Binary not found or not executable: $BINARY (build first)" >&2; exit 1; }
    mkdir -p "$bin_dir" "$app_dir" "$unit_dir"
    install -m 0755 "$BINARY" "$bin_dir/linux-wallpaper-engine"
    if [[ -x "$ENGINE_BINARY" ]]; then install -m 0755 "$ENGINE_BINARY" "$bin_dir/lwe-engine"; fi
    if [[ -f "$LAYER_PLUGIN" ]]; then mkdir -p "$abs_prefix/lib/qt6/plugins/wayland-shell-integration"; if [[ -n "$DESTDIR" ]]; then mkdir -p "$stage$abs_prefix/lib/qt6/plugins/wayland-shell-integration"; install -m 0755 "$LAYER_PLUGIN" "$stage$abs_prefix/lib/qt6/plugins/wayland-shell-integration/liblwe-layer-shell.so"; else mkdir -p "$abs_prefix/lib/qt6/plugins/wayland-shell-integration"; install -m 0755 "$LAYER_PLUGIN" "$abs_prefix/lib/qt6/plugins/wayland-shell-integration/liblwe-layer-shell.so"; fi; fi
    if [[ -x "$ENGINE_BINARY" ]]; then install -m 0755 "$ENGINE_BINARY" "$bin_dir/lwe-engine"; fi
    if [[ -f "$LAYER_PLUGIN" ]]; then mkdir -p "$target_prefix/lib/qt6/plugins/wayland-shell-integration"; install -m 0755 "$LAYER_PLUGIN" "$target_prefix/lib/qt6/plugins/wayland-shell-integration/liblwe-layer-shell.so"; fi
    install -m 0644 "$SCRIPT_DIR/linux-wallpaper-engine.desktop" "$app_dir/linux-wallpaper-engine.desktop"
    sed "s|%PREFIX%|$target_prefix|g" "$SCRIPT_DIR/linux-wallpaper-engine.service" > "$target_service"
    echo "Installed user files in $bin_dir, $app_dir, $unit_dir"

    if [[ $AUTOSTART -eq 1 ]]; then
        systemctl --user daemon-reload
        systemctl --user enable --now linux-wallpaper-engine.service
        echo "Enabled systemd --user autostart."
    else
        echo "Autostart not enabled. Run: systemctl --user enable --now linux-wallpaper-engine.service"
    fi
}

install_prefix() {
    local abs_prefix="${PREFIX}"
    local bin_dir="$abs_prefix/bin"
    local app_dir="$abs_prefix/share/applications"
    local unit_dir="$abs_prefix/lib/systemd/user"

    if [[ -n "$DESTDIR" ]]; then
        local stage="$DESTDIR"
        bin_dir="$stage$bin_dir"
        app_dir="$stage$app_dir"
        unit_dir="$stage$unit_dir"
    fi

    if [[ $UNINSTALL -eq 1 ]]; then
        rm -f "$bin_dir/linux-wallpaper-engine" "$bin_dir/lwe-engine" "$app_dir/linux-wallpaper-engine.desktop" "$unit_dir/linux-wallpaper-engine.service" "$abs_prefix/lib/qt6/plugins/wayland-shell-integration/liblwe-layer-shell.so"
        echo "Removed files under $abs_prefix."
        return
    fi

    [[ -x "$BINARY" ]] || { echo "Binary not found or not executable: $BINARY (build first)" >&2; exit 1; }
    mkdir -p "$bin_dir" "$app_dir" "$unit_dir"
    install -m 0755 "$BINARY" "$bin_dir/linux-wallpaper-engine"
    install -m 0644 "$SCRIPT_DIR/linux-wallpaper-engine.desktop" "$app_dir/linux-wallpaper-engine.desktop"
    sed "s|%PREFIX%|$abs_prefix|g" "$SCRIPT_DIR/linux-wallpaper-engine.service" > "$unit_dir/linux-wallpaper-engine.service"
    echo "Installed prefix files under ${DESTDIR:-$abs_prefix}"

    if [[ $AUTOSTART -eq 1 && -z "$DESTDIR" ]]; then
        systemctl --user daemon-reload
        systemctl --user enable --now linux-wallpaper-engine.service
        echo "Enabled systemd --user autostart."
    fi
}

if [[ "$MODE" == "user" && -n "$DESTDIR" ]]; then
    echo "--destdir cannot be combined with --user; use --prefix DIR" >&2
    exit 2
fi

if [[ "$MODE" == "user" ]]; then
    install_user
else
    # A relative --prefix would produce an invalid ExecStart in the systemd unit.
    PREFIX="$(realpath -m -- "$PREFIX")"
    install_prefix
fi
