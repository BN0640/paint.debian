#!/bin/sh
# Baixa do repositório oficial do Debian só os cabeçalhos do Qt6 e o moc, e os
# extrai em .build-deps, sem sudo. Desnecessário se qt6-base-dev estiver instalado.
set -eu
cd "$(dirname "$0")/.."
mkdir -p .build-deps/debs .build-deps/root
(cd .build-deps/debs && apt-get download qt6-base-dev qt6-base-dev-tools)
for deb in .build-deps/debs/*.deb; do dpkg-deb -x "$deb" .build-deps/root; done
