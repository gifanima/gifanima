#!/usr/bin/env bash
set -euo pipefail

PROJECT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
APPDIR="$PROJECT_DIR/build/AppDir"
APPIMAGETOOL="${APPIMAGETOOL:-/home/davi/.gemini/antigravity/brain/ddb3aaf8-0c37-4819-b64d-6e5b65843321/scratch/tools/appimagetool-x86_64.AppImage}"
OUT_APPIMAGE="$PROJECT_DIR/gifanima-x86_64.AppImage"

if [[ ! -x "$PROJECT_DIR/gifanima" || ! -x "$PROJECT_DIR/gifanima-launcher" ]]; then
    echo "Binaries not found; run 'make' first." >&2
    exit 1
fi

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" \
         "$APPDIR/usr/lib" \
         "$APPDIR/usr/share/gifanima" \
         "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons"

# Binaries (ultra-lean pure-Wayland daemon + on-demand GTK4 launcher)
cp "$PROJECT_DIR/gifanima" "$APPDIR/usr/bin/gifanima"
cp "$PROJECT_DIR/gifanima-launcher" "$APPDIR/usr/bin/gifanima-launcher"
chmod +x "$APPDIR/usr/bin/gifanima" "$APPDIR/usr/bin/gifanima-launcher"

# Assets & icons
cp -r "$PROJECT_DIR/assets/"* "$APPDIR/usr/share/gifanima/"
cp -r "$PROJECT_DIR/assets/icons/"* "$APPDIR/usr/share/icons/"
cp "$PROJECT_DIR/assets/gifanima.desktop" "$APPDIR/usr/share/applications/gifanima.desktop"
cp "$PROJECT_DIR/assets/gifanima.desktop" "$APPDIR/gifanima.desktop"
cp "$PROJECT_DIR/assets/icons/hicolor/256x256/apps/gifanima.png" "$APPDIR/gifanima.png"
ln -sf gifanima.png "$APPDIR/.DirIcon"

# Bundle key non-base libs that some distros may lack
for libpattern in "libgtk4-layer-shell.so*" "libgif.so*"; do
    for lib in /usr/lib/$libpattern /usr/lib64/$libpattern; do
        if [[ -e "$lib" ]]; then
            cp -P "$lib" "$APPDIR/usr/lib/" || true
        fi
    done
done

# AppRun entry script
cat > "$APPDIR/AppRun" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
APPDIR="$(dirname "$(readlink -f "$0")")"
export APPDIR
export LD_LIBRARY_PATH="${APPDIR}/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="${APPDIR}/usr/share:${XDG_DATA_DIRS:-/usr/local/share:/usr/share}"
exec "${APPDIR}/usr/bin/gifanima" "$@"
EOF
chmod +x "$APPDIR/AppRun"

# Build AppImage (works even if FUSE is restricted via APPIMAGE_EXTRACT_AND_RUN=1)
rm -f "$OUT_APPIMAGE"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$APPIMAGETOOL" --no-appstream "$APPDIR" "$OUT_APPIMAGE"
chmod +x "$OUT_APPIMAGE"
ls -lh "$OUT_APPIMAGE"
