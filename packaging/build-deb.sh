#!/bin/sh
# Monta o pacote .deb em dist/ a partir de build/paint-debian.
set -eu
umask 022
cd "$(dirname "$0")/.."
: "${VERSION:?}" "${ARCH:?}"
root=build/deb
rm -rf "$root"
install -Dm755 build/paint-debian "$root/usr/bin/paint-debian"
strip --strip-unneeded "$root/usr/bin/paint-debian"
install -Dm644 packaging/paint-debian.desktop "$root/usr/share/applications/paint-debian.desktop"
install -Dm644 packaging/copyright "$root/usr/share/doc/paint-debian/copyright"
install -d "$root/usr/share/icons/hicolor/scalable/apps" "$root/usr/share/man/man1"
# O ícone sai do próprio código, para haver uma só cópia dele.
sed -n '/<svg xmlns="http:\/\/www.w3.org\/2000\/svg" viewBox="0 0 64 64">/,/<\/svg>/p' src/icons.cpp \
    | sed 's/^    return R"svg(//; s/)svg";$//' > "$root/usr/share/icons/hicolor/scalable/apps/paint-debian.svg"
printf 'paint-debian (%s) unstable; urgency=medium\n\n  * Versão %s.\n\n -- paint.debian <paint-debian@localhost>  %s\n' \
    "$VERSION" "$VERSION" "$(date -R)" | gzip -9n > "$root/usr/share/doc/paint-debian/changelog.gz"
gzip -9nc > "$root/usr/share/man/man1/paint-debian.1.gz" <<MAN
.TH PAINT-DEBIAN 1 "" "paint.debian $VERSION"
.SH NAME
paint-debian \- image editor with layers, effects and the paint.net workflow
.SH SYNOPSIS
.B paint-debian
[\fB\-\-new\-instance\fR] [\fIfiles\fR...]
.br
.B paint-debian
(\fB\-c\fR \fIcommand\fR | \fB\-m\fR \fImacro\fR)... (\fB\-o\fR \fIpath\fR | \fB\-\-in\-place\fR) \fIfiles\fR...
.SH DESCRIPTION
Opens the given images. If the editor is already running, they open in its window.
.PP
With \fB\-c\fR or \fB\-m\fR it edits the files and saves them without opening a window.
Run \fBpaint-debian \-\-list\-commands\fR for the commands.
.SH OPTIONS
.TP
.B \-\-new\-instance
Start a separate process instead of reusing the open window.
.TP
.BI \-c " command"
Edit command, e.g. "resize 50%". Repeat it, or separate commands with ";".
.TP
.BI \-m " macro"
Run a saved macro (name) or a macro file, mixed with \fB\-c\fR in order.
.TP
.BI \-o " path"
Output file, or a folder (ends with / or several inputs).
.TP
.B \-\-in\-place
Overwrite the input files.
.TP
.BI \-\-save\-option " name=value"
File option, e.g. quality=90.
.TP
.B \-\-list\-commands ", " \-\-list\-effects ", " \-\-list\-macros
Show the commands, the effects and their parameters, or the saved macros.
.SH FILES
.TP
.I ~/.local/share/paint-debian/macros/*.macro
Saved macros: text files with one command per line.
MAN
# Dependências de bibliotecas calculadas a partir do binário
mkdir -p build/shlibs/debian
printf 'Source: paint-debian\n\nPackage: paint-debian\nArchitecture: any\n' > build/shlibs/debian/control
deps=$(cd build/shlibs && dpkg-shlibdeps -O ../deb/usr/bin/paint-debian 2>/dev/null | sed -n 's/^shlibs:Depends=//p')
[ -n "$deps" ]
install -d "$root/DEBIAN"
cat > "$root/DEBIAN/control" <<CTL
Package: paint-debian
Version: $VERSION
Architecture: $ARCH
Maintainer: paint.debian <paint-debian@localhost>
Installed-Size: $(du -sk "$root/usr" | cut -f1)
Depends: $deps, qt6-svg-plugins
Recommends: qt6-image-formats-plugins, kimageformat6-plugins
Section: graphics
Priority: optional
Description: image editor with the workflow of paint.net
 paint.debian is an independent raster image editor written with Qt 6. It
 follows the layout, tools and keyboard shortcuts of paint.net: floating
 Tools, History, Layers and Colors windows, blending modes, adjustments and
 effects with live preview, and shapes, gradients and text that stay editable
 until finished.
CTL
(cd "$root" && find usr -type f -exec md5sum {} + > DEBIAN/md5sums)
find "$root" -type d -exec chmod 755 {} +
mkdir -p dist
dpkg-deb --root-owner-group -Zxz --build "$root" "dist/paint-debian_${VERSION}_${ARCH}.deb"

# Cópia opcional para uma pasta de releases local (por exemplo, uma pasta
# sincronizada entre PCs). O caminho fica em .release-dir, fora do Git.
if [ -f .release-dir ]; then
    dest=$(head -n1 .release-dir)
    if [ -d "$dest" ]; then
        rm -f "$dest"/paint-debian_*_"$ARCH".deb
        cp "dist/paint-debian_${VERSION}_${ARCH}.deb" "$dest/"
        echo "Copiado para $dest"
    fi
fi
