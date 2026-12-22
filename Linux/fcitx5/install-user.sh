#!/usr/bin/env bash
# Per-user install of fcitx5-vikey (no root): the addon in ~/.local/lib/fcitx5, its confs in ~/.local/share/fcitx5,
# Vikey added to the fcitx5 profile after Lotus (backup first), then fcitx5 restarted with that addon dir.
# Way back: cp ~/.config/fcitx5/profile.bak.2026-12-21-vikey ~/.config/fcitx5/profile && fcitx5 -d --replace
set -euo pipefail
F="$(cd "$(dirname "$0")" && pwd)"; LIB="$HOME/.local/lib/fcitx5"
mkdir -p "$LIB" "$HOME/.local/share/fcitx5/addon" "$HOME/.local/share/fcitx5/inputmethod"
install -m 644 "$F/build/vikey.so" "$LIB/vikey.so"   # new inode: cp over the .so a running fcitx5 has mapped crashes it
cp "$F/vikey-addon.conf" "$HOME/.local/share/fcitx5/addon/vikey.conf"
cp "$F/vikey-im.conf" "$HOME/.local/share/fcitx5/inputmethod/vikey.conf"
P="$HOME/.config/fcitx5/profile"
[ -e "$P.bak.2026-12-21-vikey" ] || cp "$P" "$P.bak.2026-12-21-vikey"
grep -q '^Name=vikey' "$P" || sed -i 's/^\[GroupOrder\]/[Groups\/0\/Items\/2]\n# Name\nName=vikey\n# Layout\nLayout=\n\n[GroupOrder]/' "$P"
FCITX_ADDON_DIRS="$LIB:/usr/lib/x86_64-linux-gnu/fcitx5" fcitx5 -d --replace >/dev/null 2>&1
sleep 2; pgrep -a -x fcitx5; fcitx5-remote -o; fcitx5-remote -s vikey; sleep 0.5; echo "current IM: $(fcitx5-remote -n)"
