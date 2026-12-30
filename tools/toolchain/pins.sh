# The released sources the tools are built from, each by address and SHA-256, and simavr's by its commit. Sourced by
# build.sh, sources.sh, draft.sh and test.sh.
# The GNU archives and avr-libc's and avrdude's were checked against their signatures when pinned.
binutils=2.45
gcc=15.3.0
gmp=6.3.0
mpfr=4.2.2
mpc=1.3.1
avr_libc=2.2.1
avrdude=8.3
# the emulator of the chip: simavr, 42 commits after its 1.8
simavr=1.8
simavr_commit=56ceb63de7a9529f24eddd3f5114c6a38fb3a1ae

# name | file | SHA-256 | address
sources="
binutils|binutils-$binutils.tar.xz|c50c0e7f9cb188980e2cc97e4537626b1672441815587f1eab69d2a1bfbef5d2|https://ftp.gnu.org/gnu/binutils/binutils-$binutils.tar.xz
gcc|gcc-$gcc.tar.xz|fa59c1beef8995f27c4d71c1df227587189315d3e6faff1bb4306e61b0c530eb|https://ftp.gnu.org/gnu/gcc/gcc-$gcc/gcc-$gcc.tar.xz
gmp|gmp-$gmp.tar.xz|a3c2b80201b89e68616f4ad30bc66aee4927c3ce50e33929ca819d5c43538898|https://ftp.gnu.org/gnu/gmp/gmp-$gmp.tar.xz
mpfr|mpfr-$mpfr.tar.xz|b67ba0383ef7e8a8563734e2e889ef5ec3c3b898a01d00fa0a6869ad81c6ce01|https://ftp.gnu.org/gnu/mpfr/mpfr-$mpfr.tar.xz
mpc|mpc-$mpc.tar.gz|ab642492f5cf882b74aa0cb730cd410a81edcdbec895183ce930e706c1c759b8|https://ftp.gnu.org/gnu/mpc/mpc-$mpc.tar.gz
avr-libc|avr-libc-$avr_libc.tar.bz2|006a6306cbbc938c3bdb583ac54f93fe7d7c8cf97f9cde91f91c6fb0273ab465|https://github.com/avrdudes/avr-libc/releases/download/avr-libc-2_2_1-release/avr-libc-$avr_libc.tar.bz2
avrdude|avrdude-$avrdude.tar.gz|6c6fe3606f2ef331e502fb9c1d418ba09eb9705e811efbe18259025a9787ee3d|https://github.com/avrdudes/avrdude/archive/refs/tags/v$avrdude.tar.gz
"

sha256() {
  if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1
}

# download <address> <file>: one that stands still is given up and taken up again where it stopped
download() {
  local try status
  for try in 1 2 3 4 5 6 7 8 9 10; do
    status=0
    curl -fsSL -C - --connect-timeout 30 --speed-limit 10000 --speed-time 60 -o "$2.part" "$1" || status=$?
    if [ "$status" = 0 ]; then
      mv "$2.part" "$2"
      return
    fi
    echo "try $try of $1 ended with curl's $status" >&2
    if [ "$status" = 33 ]; then rm -f "$2.part"; fi  # this server can't take one up: from the start
    sleep 5
  done
  return 1
}

# simavr_into <folder>: simavr's sources at the pinned commit, which git checks by its name
simavr_into() {
  [ -d "$1/.git" ] || git init -q "$1"
  git -C "$1" -c http.lowSpeedLimit=1000 -c http.lowSpeedTime=60 fetch -q --depth 1 \
    https://github.com/buserror/simavr "$simavr_commit"
  git -C "$1" checkout -q "$simavr_commit"
}

# fetch <folder>: every source into it, checked. One that is there already with the right sum is not fetched again.
fetch() {
  mkdir -p "$1"
  local name file sum url
  while IFS='|' read -r name file sum url; do
    [ -n "$name" ] || continue
    if [ ! -f "$1/$file" ] || [ "$(sha256 "$1/$file")" != "$sum" ]; then
      download "$url" "$1/$file"
    fi
    if [ "$(sha256 "$1/$file")" != "$sum" ]; then
      echo "$file from $url is not the pinned file (SHA-256 $(sha256 "$1/$file"), pinned $sum)" >&2
      return 1
    fi
  done <<<"$sources"
}
