#!/bin/sh
# CWirc - build or test the Debian package, inside a Debian or Ubuntu
# container (as root), with the source tree in /src :
#
#   ci/build-deb.sh build SUFFIX   build cwirc_<version>SUFFIX_<arch>.deb into
#                                  /src/out (SUFFIX : ~deb12, ~ubuntu24.04 ...)
#                                  and check it with lintian
#   ci/build-deb.sh test           install /src/out/cwirc_*.deb (with its
#                                  dependencies) and check what it put where
#
# e.g. docker run --rm -v "$PWD:/src" debian:bookworm sh /src/ci/build-deb.sh build ~deb12
#
# (c) Steve Thielemann KX4XD - 2026. GNU GPL : see COPYING
set -eu
export DEBIAN_FRONTEND=noninteractive
SRC=/src
OUT=$SRC/out

apt_install() {
  apt-get update -qq
  apt-get install -y -qq --no-install-recommends "$@" >/dev/null
}

case "${1:-}" in
build)
  suffix=${2:?suffix, e.g. ~deb12}
  apt_install build-essential debhelper cmake pkgconf libgtk2.0-dev \
    libasound2-dev dpkg-dev lintian

  # Build from a copy : the build writes next to the source
  rm -rf /tmp/cwirc
  mkdir -p /tmp/cwirc/cwirc
  tar -C "$SRC" --exclude=./.git --exclude=./build --exclude=./build-x86 \
    --exclude=./obj --exclude=./dist --exclude=./dist-x86 --exclude=./out \
    -cf - . | tar -C /tmp/cwirc/cwirc -xf -
  cd /tmp/cwirc/cwirc

  # This release's version : 2.1.0-1~deb12 ...
  sed -i "1s/(\([^)]*\))/(\1$suffix)/" debian/changelog
  head -1 debian/changelog

  dpkg-buildpackage -b -us -uc
  cd ..
  echo "== lintian"
  lintian --fail-on error --info ./*.deb
  mkdir -p "$OUT"
  cp ./*.deb "$OUT"/
  [ -n "${HOST_UID:-}" ] && chown -R "$HOST_UID" "$OUT" || true
  ls -l "$OUT"
  ;;

test)
  deb=$(ls "$OUT"/cwirc_*.deb)
  apt_install "$deb"
  echo "== files"
  dpkg -L cwirc | grep -v '/$' | sort
  fail=0
  check() {
    if [ -e "$1" ]; then echo "ok   $1"; else echo "FAIL $1 missing"; fail=1; fi
  }
  plugin=$(dpkg -L cwirc | grep '/hexchat/plugins/cwirc.so$' || true)
  check "${plugin:-/usr/lib/<arch>/hexchat/plugins/cwirc.so}"
  check /usr/bin/cwirc_frontend
  ext=$(dpkg -L cwirc | grep '/cwirc/extensions/cw_practice$' || true)
  check "${ext:-/usr/lib/<arch>/cwirc/extensions/cw_practice}"
  check /usr/lib/udev/rules.d/70-cwirc-usbkey.rules
  # The docs and the manual page : in the package (Ubuntu's minimized images
  # tell dpkg to skip /usr/share/doc and /usr/share/man when installing)
  in_package() {
    if dpkg-deb -c "$deb" | grep -q "$1"; then echo "ok   $1 (in the package)"
    else echo "FAIL $1 not in the package"; fail=1; fi
  }
  in_package ./usr/share/doc/cwirc/MANUAL
  in_package ./usr/share/man/man1/cwirc_frontend.1
  # HexChat looks for plugins in its own folder : the plugin must be there
  hexchat_dir=$(dpkg -L hexchat | grep '/hexchat/plugins$' | head -1 || true)
  if [ -n "$hexchat_dir" ] && [ "$(dirname "$plugin")" != "$hexchat_dir" ]; then
    echo "FAIL plugin in $(dirname "$plugin"), HexChat's plugins in $hexchat_dir"
    fail=1
  fi
  echo "== libraries"
  for f in "$plugin" /usr/bin/cwirc_frontend "$ext"; do
    if ldd "$f" | grep 'not found'; then echo "FAIL $f"; fail=1; else echo "ok   $f"; fi
  done
  # cw_practice runs on its own : its --print mode shows a practice block
  echo "== cw_practice --print"
  HOME=/tmp "$ext" --print | head -3 || { echo "FAIL cw_practice"; fail=1; }
  [ $fail = 0 ] && echo "ALL OK" || { echo "FAILED"; exit 1; }
  ;;

*)
  echo "usage: $0 build SUFFIX | test" >&2
  exit 2
  ;;
esac
