#!/usr/bin/env bash
# linux.sh build|test <folder>: build.sh or test.sh in a fresh AlmaLinux 9, whose glibc 2.34 is the oldest the tools
# run on. The folder gets the archives (build) or holds them (test).
#   ENGINE=podman  another than docker
#   WORK=<folder>  keeps build.sh's work folder, so that a second build compiles only what changed
#   JOBS=<n>       compiles that many files at once
#   SIMPLICIAL=<folder>  a Simplicial checkout, which test needs
set -euo pipefail

image=quay.io/almalinuxorg/almalinux:9@sha256:b47d8370be0b2981b257c5ecbb02ead92be6c9a248502e84de149ee51c1eaf2f
step=$1
mkdir -p "$2"
folder=$(cd "$2" && pwd)
repo=$(cd "$(dirname "$0")/../.." && pwd)
engine=${ENGINE:-docker}

simplicial=()
if [ "$step" = test ]; then
  : "${SIMPLICIAL:?a Simplicial checkout, which has the protocol}"
  simplicial=(-v "$(cd "$SIMPLICIAL" && pwd):/simplicial:ro" -e SIMPLICIAL=/simplicial)
fi

case $step in
  build) packages="gcc gcc-c++ make cmake git bison flex patch xz bzip2 diffutils file findutils m4 python3 which libstdc++-static" ;;
  test) packages="gcc-c++ make cmake git findutils diffutils which python3 elfutils-libelf-devel pkgconf-pkg-config binutils zip" ;;
  *)
    echo "usage: linux.sh build|test <folder>" >&2
    exit 1
    ;;
esac

work=()
if [ -n "${WORK:-}" ]; then
  mkdir -p "$WORK"
  work=(-v "$(cd "$WORK" && pwd):/work")
fi

# label=disable: under SELinux the folders are shared as they are, without new labels
"$engine" run --rm --security-opt label=disable -v "$repo:/repo:ro" -v "$folder:/out" ${work[@]+"${work[@]}"} ${simplicial[@]+"${simplicial[@]}"} \
  -e JOBS="${JOBS:-}" "$image" bash -c \
  "dnf -y -q --enablerepo=crb install $packages >/dev/null && /repo/tools/toolchain/$step.sh /out /work"
