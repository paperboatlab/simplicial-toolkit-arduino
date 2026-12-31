#!/bin/sh
# try-clean.sh PACKAGES BUILD OPTIBOOT.hex SIMPLICIAL: the install on clean computers, before a release. Fedora, Ubuntu 24.04 and
# Debian 13 in new containers that get Paperboat's package and nothing else; try-install.sh in each; then the program it
# built goes to an emulated Uno with the avrdude installed there. Needs podman.
# PACKAGES: what try-install.sh takes, and Paperboat's paperboat-cli rpm and deb.
# BUILD: this repository's CMake build with -DSIMAVR: its test_sim is the emulated Uno.
# OPTIBOOT: the Uno's bootloader (ArduinoCore-avr, bootloaders/optiboot/optiboot_atmega328.hex).
# SIMPLICIAL: a Simplicial checkout, for the header of the line to the board.
# GH_TOKEN, where it is set, goes into the containers: an install by name asks GitHub, which soon refuses without one.
set -u
root="$(cd "$(dirname "$0")/.." && pwd)"
packages="$(cd "$1" && pwd)"
build="$(cd "$2" && pwd)"
optiboot="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
simplicial="$(cd "$4" && pwd)"
out="$(mktemp -d)"
name="try-arduino-$$"
# (podman unshare: a container's files can be another user's)
trap 'podman rm -f -t 0 "$name" >/dev/null 2>&1; podman unshare rm -rf "$out"' EXIT
failed=0

# Without recommends: Paperboat's packages recommend Podman, which a person may not have. The Ubuntu and Debian images
# lack what any desktop of theirs has and Paperboat uses: CA certificates, and ssh-keygen, which checks its index.
dnf="dnf -y -q install --setopt=install_weak_deps=False $packages/paperboat-cli-*.rpm"
apt="apt-get update -qq && DEBIAN_FRONTEND=noninteractive apt-get install -y -qq --no-install-recommends ca-certificates openssh-client $packages/paperboat-cli_*.deb"

for system in "registry.fedoraproject.org/fedora:latest|$dnf" "docker.io/library/ubuntu:24.04|$apt" \
  "docker.io/library/debian:13|$apt"; do
  image="${system%%|*}"
  echo "== $image"
  podman rm -f -t 0 "$name" >/dev/null 2>&1
  podman run -d --name "$name" --security-opt label=disable -v "$root:$root:ro" -v "$packages:$packages:ro" -v "$simplicial:$simplicial:ro" \
    -v "$out:$out" -v /dev/pts:/hostpts "$image" sleep infinity >/dev/null || { failed=1; continue; }
  if ! podman exec "$name" sh -c "${system#*|}" >"$out/paperboat.log" 2>&1; then
    echo "FAILED  Paperboat's package installs"
    tail -15 "$out/paperboat.log" | sed 's/^/        /'
    failed=1
    continue
  fi
  work="$out/$(basename "$image" | tr : -)"
  podman exec -e GH_TOKEN "$name" "$root/tools/try-install.sh" "$packages" "$work" "$simplicial" || failed=1

  # test_sim starts this as avrdude: the container's avrdude, on the same pseudo terminal
  mkdir -p "$work/send/bin"
  cat >"$work/send/bin/avrdude" <<EOF
#!/bin/sh
left=\$#
while [ \$left -gt 0 ]; do
  word="\$1"
  shift
  left=\$((left - 1))
  case "\$word" in
    */etc/avrdude.conf) word="$work/paperboat/tools/avrdude/etc/avrdude.conf" ;;
    /dev/pts/*) word="/hostpts/\${word#/dev/pts/}" ;;
  esac
  set -- "\$@" "\$word"
done
exec podman exec "$name" "$work/paperboat/tools/avrdude/bin/avrdude" "\$@"
EOF
  chmod +x "$work/send/bin/avrdude"
  if "$build/test_sim" "$work/programs" --upload "$work/send" "$optiboot" >"$out/send.log" 2>&1; then
    echo "ok      the installed avrdude sends that program to the emulated Uno, and it runs"
  else
    echo "FAILED  the installed avrdude sends that program to the emulated Uno"
    tail -15 "$out/send.log" | sed 's/^/        /'
    failed=1
  fi
done
exit $failed
