#!/usr/bin/env bash
# build.sh <out folder> [<work folder>]: builds avr-gcc, avrdude and the chip's emulator for this computer from the
# released sources in pins.sh, and writes avr-gcc-<version>-<platform>.tar.gz, avrdude-<version>-<platform>.tar.gz and
# avr-emulator-<version>-<platform>.tar.gz into <out folder>.
# The work folder's path must have no spaces. JOBS=<n> compiles that many files at once (every core without it).
# Linux builds go through linux.sh, so that they run on glibc 2.34.
set -euo pipefail

# The chips the toolchain has libraries for, and their architectures. A next board is one more of each (a Mega:
# atmega2560 after a space, avr6 after a comma). A program for any other chip doesn't link.
chips="atmega328p"
archs="avr5"

here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd)
mkdir -p "${2:-$out/work}"
work=$(cd "${2:-$out/work}" && pwd)
. "$here/pins.sh"

case "$(uname -s) $(uname -m)" in
  "Linux x86_64") platform=linux-x86_64 ;;
  "Linux aarch64") platform=linux-arm64 ;;
  "Darwin arm64") platform=darwin-arm64 ;;
  *)
    echo "there is no build for $(uname -s) on $(uname -m)" >&2
    exit 1
    ;;
esac
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN)}
ldflags=""
zlib=--without-system-zlib
if [ "$(uname -s)" = Darwin ]; then
  export MACOSX_DEPLOYMENT_TARGET=14.0  # the oldest macOS the tools run on
  zlib=--with-system-zlib               # macOS has it; the copy in the sources doesn't compile with a current Xcode
else
  # The C++ library goes into the programs. libgcc_s stays the computer's own, which every glibc system has: linked
  # in from AlmaLinux it asks for a function that glibc only has from 2.35 on.
  ldflags="-static-libstdc++"
fi

# Configured for folders that exist nowhere and installed into a stage folder: a tool that had to be where it was
# built would not run.
gcc_prefix=/nonexistent/avr-gcc
avrdude_prefix=/nonexistent/avrdude
emulator_root=$work/stage/nonexistent/avr-emulator  # copied from here into its archive: it finds nothing beside itself
stage=$work/stage
src=$work/src
gcc_root=$stage$gcc_prefix
avrdude_root=$stage$avrdude_prefix

step() {  # <function>: runs it and says how long it took
  local from=$SECONDS
  echo "== $1"
  "$1"
  echo "== $1 took $((SECONDS - from)) s"
}

sources_unpacked() {
  local name file sum url folder
  fetch "$work/downloads"
  mkdir -p "$src"
  while IFS='|' read -r name file sum url; do
    [ -n "$name" ] || continue
    folder=${file%.tar.*}
    [ -d "$src/$folder" ] && continue
    rm -rf "$src/unpacking"
    mkdir "$src/unpacking"
    tar -xf "$work/downloads/$file" -C "$src/unpacking"
    mv "$src/unpacking/$folder" "$src/$folder"
    rmdir "$src/unpacking"
  done <<<"$sources"
  # GCC builds these three itself when they lie in its sources, and links them into the compiler
  ln -sfn "../gmp-$gmp" "$src/gcc-$gcc/gmp"
  ln -sfn "../mpfr-$mpfr" "$src/gcc-$gcc/mpfr"
  ln -sfn "../mpc-$mpc" "$src/gcc-$gcc/mpc"
}

build_binutils() (
  mkdir -p "$work/build/binutils"
  cd "$work/build/binutils"
  [ -f Makefile ] || CFLAGS=-O2 CXXFLAGS=-O2 LDFLAGS="$ldflags" "$src/binutils-$binutils/configure" \
    --prefix="$gcc_prefix" --target=avr --disable-nls --disable-werror --disable-gdb --disable-sim --disable-gprofng \
    --without-debuginfod --without-zstd $zlib
  make -j"$jobs" MAKEINFO=true
  make install DESTDIR="$stage" MAKEINFO=true
)

build_gcc() (
  export PATH="$gcc_root/bin:$PATH"
  mkdir -p "$work/build/gcc"
  cd "$work/build/gcc"
  [ -f Makefile ] || CFLAGS=-O2 CXXFLAGS=-O2 LDFLAGS="$ldflags" "$src/gcc-$gcc/configure" \
    --prefix="$gcc_prefix" --target=avr --enable-languages=c,c++ --with-multilib-list="$archs" \
    --disable-nls --disable-libssp --disable-libcc1 --disable-werror --without-isl --without-zstd $zlib \
    --enable-version-specific-runtime-libs --with-pkgversion=Paperboat --with-stage1-ldflags="$ldflags" \
    --with-bugurl=https://github.com/paperboatlab/simplicial-toolkit-for-arduino/issues
  make -j"$jobs" MAKEINFO=true
  make install DESTDIR="$stage" MAKEINFO=true
)

build_avr_libc() (
  export PATH="$gcc_root/bin:$PATH"
  local chip
  for chip in $chips; do
    if [ "$(avr-gcc -mmcu="$chip" -print-multi-directory)" = . ]; then
      echo "the compiler has no libraries for $chip: its architecture is missing in archs" >&2
      exit 1
    fi
  done
  mkdir -p "$work/build/avr-libc"
  cd "$work/build/avr-libc"
  if [ ! -f Makefile ]; then
    "$src/avr-libc-$avr_libc/configure" --prefix="$gcc_prefix" --host=avr \
      --build="$("$src/avr-libc-$avr_libc/config.guess")"
  fi
  # avr-libc has a startup file and a library for every chip it knows: only those of our chips are built
  awk -v chips="$chips" '/^SUBDIRS = / { print "SUBDIRS = " chips; more = /\\$/; next }
    more { more = /\\$/; next }
    { print }' avr/devices/Makefile >avr/devices/Makefile.ours
  cmp -s avr/devices/Makefile.ours avr/devices/Makefile || cp avr/devices/Makefile.ours avr/devices/Makefile
  make -j"$jobs"
  make install DESTDIR="$stage"
)

build_avrdude() (
  # no library that isn't named here gets in: the programmers on a serial port need none
  cmake -S "$src/avrdude-$avrdude" -B "$work/build/avrdude" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$avrdude_prefix" -DBUILD_DOC=OFF -DFORCE_DISABLE_PYTHON_SUPPORT=ON -DHAVE_LINUXGPIO=OFF \
    -DHAVE_LINUXSPI=OFF -DHAVE_PARPORT=OFF -DHAVE_LIBELF=OFF -DHAVE_LIBUSB=OFF -DHAVE_LIBUSB_1_0=OFF \
    -DHAVE_LIBUSB_WIN32=OFF -DHAVE_LIBHIDAPI=OFF -DHAVE_LIBFTDI=OFF -DHAVE_LIBFTDI1=OFF -DHAVE_LIBREADLINE=OFF \
    -DHAVE_LIBSERIALPORT=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Git=ON  # or it takes the version of a repository around it
  cmake --build "$work/build/avrdude" -j "$jobs"
  DESTDIR="$stage" cmake --install "$work/build/avrdude"
)

build_emulator() (
  simavr_into "$src/simavr"
  # without libelf, which not every computer has: the emulator reads Intel HEX itself. The headers that name the chips
  # are made first, on their own: with them, make -j compiles before they are there
  local simavr_make=(make -C "$src/simavr/simavr" HOMEBREW_PREFIX=/nonexistent
    C_LIBELF= LD_LIBELF= C_LIBDWARF= LD_LIBDWARF=)
  "${simavr_make[@]}" config
  "${simavr_make[@]}" libsimavr -j"$jobs"
  mkdir -p "$emulator_root/bin"
  "${CXX:-c++}" -std=c++20 -O2 $ldflags -isystem "$src/simavr/simavr/sim" "$here/../emulator/emulator.cpp" \
    "$src"/simavr/simavr/obj-*/libsimavr.a -o "$emulator_root/bin/avr-emulator"
)

strip_programs() {  # <folder or file>...: every program and plugin in them that runs on this computer
  find "$@" -type f | while IFS= read -r f; do
    case "$(od -An -tx1 -N4 "$f" | tr -d ' ')" in
      7f454c46)  # ELF
        case "$f" in
          *.so | *.so.*) strip --strip-unneeded "$f" ;;
          *) strip "$f" ;;
        esac
        ;;
      cffaedfe)  # Mach-O: arm64 runs signed code only, and stripping spoils the signature
        case "$f" in
          *.so | *.dylib) strip -x "$f" ;;
          *) strip "$f" ;;
        esac
        codesign --force --sign - "$f"
        ;;
    esac
  done
}

licences() {  # <folder> <file>...
  local to=$1
  shift
  mkdir -p "$to"
  cp "$@" "$to/"
}

finish_gcc() {
  local r=$gcc_root
  # manuals, headers for plugins of the compiler, and a tool for looking into its own intermediate files
  rm -rf "$r/share" "$r"/lib/gcc/avr/*/plugin "$r"/lib/gcc/avr/*/install-tools "$r"/libexec/gcc/avr/*/install-tools \
    "$r/bin/avr-lto-dump" "$r/bin/avr-man"
  find "$r" -name '*.la' -delete
  find "$r" -mindepth 1 -type d -empty -delete
  python3 -I "$here/pack.py" links "$r"
  # the AVR libraries lose their debug information only, with the AVR's strip
  find "$r/avr/lib" "$r/lib/gcc" -type f \( -name '*.a' -o -name '*.o' \) -exec "$r/bin/avr-strip" --strip-debug {} +
  strip_programs "$r/bin" "$r/libexec" "$r/avr/bin"
  if [ -d "$r/lib/bfd-plugins" ]; then strip_programs "$r/lib/bfd-plugins"; fi

  local l=$r/licenses
  licences "$l/gcc" "$src/gcc-$gcc"/COPYING{,.LIB,3,3.LIB,.RUNTIME}
  licences "$l/binutils" "$src/binutils-$binutils"/COPYING{,.LIB,3,3.LIB}
  licences "$l/avr-libc" "$src/avr-libc-$avr_libc/LICENSE"
  licences "$l/gmp" "$src/gmp-$gmp"/{COPYING.LESSERv3,COPYINGv2,COPYINGv3}
  licences "$l/mpfr" "$src/mpfr-$mpfr"/{COPYING,COPYING.LESSER}
  licences "$l/mpc" "$src/mpc-$mpc/COPYING.LESSER"
  licences "$l/zlib" "$src/gcc-$gcc/zlib/README"
  cat >"$r/README" <<EOF
avr-gcc $gcc, binutils $binutils and avr-libc $avr_libc for $platform, with libraries for: $chips.
Built by paperboatlab from the released sources, for the Paperboat Simplicial Toolkit for Arduino.
Licences are in licenses/. The exact sources and the scripts that built this are in avr-tools-sources.tar.gz,
offered beside this archive.
EOF
}

finish_avrdude() {
  local r=$avrdude_root
  rm -rf "${r:?}/share" "${r:?}/include" "${r:?}/lib" "${r:?}/lib64" "${r:?}/bin/elf2tag"  # a script for another bootloader
  strip_programs "$r/bin"
  licences "$r/licenses/avrdude" "$src/avrdude-$avrdude"/{COPYING,AUTHORS}
  cat >"$r/README" <<EOF
avrdude $avrdude for $platform, for programmers on a serial port: without USB, FTDI and HID libraries.
Built by paperboatlab from the released sources, for the Paperboat Simplicial Toolkit for Arduino.
Licences are in licenses/. The exact sources and the scripts that built this are in avr-tools-sources.tar.gz,
offered beside this archive.
EOF
}

finish_emulator() {
  local r=$emulator_root
  strip_programs "$r/bin"
  licences "$r/licenses/simavr" "$src/simavr/COPYING"
  cp "$here/LICENSE" "$r/licenses/avr-emulator-LICENSE"
  cat >"$r/README" <<EOF
An emulator of the ATmega328P, for running a flow with no board: avr-emulator <program.hex> <line>. It is simavr
$simavr ($simavr_commit) and a program of ours around it, built by paperboatlab for $platform for the Paperboat
Simplicial Toolkit for Arduino. Licences are in licenses/. The exact sources and the scripts that built this are in
avr-tools-sources.tar.gz, offered beside this archive.
EOF
}

pack() {
  python3 -I "$here/pack.py" pack "$gcc_root" "$out/avr-gcc-$gcc-$platform.tar.gz"
  python3 -I "$here/pack.py" pack "$avrdude_root" "$out/avrdude-$avrdude-$platform.tar.gz"
  python3 -I "$here/pack.py" pack "$emulator_root" "$out/avr-emulator-$simavr-$platform.tar.gz"
}

step sources_unpacked
rm -rf "$stage"
step build_binutils
step build_gcc
step build_avr_libc
step build_avrdude
step build_emulator
step finish_gcc
step finish_avrdude
step finish_emulator
step pack
