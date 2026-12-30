#!/usr/bin/env bash
# draft.sh <folder with the archives of every platform>: puts them, their sources and every SHA-256 on the draft
# release tools-<version of GCC>-2. A draft that is there gets the new files in place of its old ones. A published
# release is left as it is: a package pins its files.
# Publishes nothing and makes no tag. Run by the workflow, with gh allowed to write the repository's contents.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
. "$here/pins.sh"
dir=$(cd "$1" && pwd)
name=tools-$gcc-2  # tools-$gcc has no emulator, and is published

for platform in linux-x86_64 linux-arm64 darwin-arm64; do
  for file in "avr-gcc-$gcc-$platform.tar.gz" "avrdude-$avrdude-$platform.tar.gz" \
    "avr-emulator-$simavr-$platform.tar.gz"; do
    if [ ! -f "$dir/$file" ]; then
      echo "$file is missing" >&2
      exit 1
    fi
  done
done
"$here/sources.sh" "$dir"
(cd "$dir" && sha256sum -- *.tar.gz | tee SHA256SUMS)

notes="avr-gcc $gcc, avrdude $avrdude and avr-emulator $simavr, built from released sources by run $GITHUB_RUN_ID at $GITHUB_SHA.
SHA256SUMS lists every file. avr-tools-sources.tar.gz holds the sources and the scripts that built the archives."
# the list of releases shows drafts too, which a look up by tag doesn't
draft=$(gh api --paginate 'repos/{owner}/{repo}/releases' --jq ".[] | select(.tag_name == \"$name\") | .draft")
case $draft in
  "")
    gh release create "$name" --draft --title "$name" --target "$GITHUB_SHA" --notes "$notes" \
      "$dir"/*.tar.gz "$dir/SHA256SUMS"
    ;;
  true)
    gh release view "$name" --json assets --jq '.assets[].name' | while IFS= read -r old; do
      gh release delete-asset "$name" "$old" --yes
    done
    gh release upload "$name" "$dir"/*.tar.gz "$dir/SHA256SUMS"
    gh release edit "$name" --target "$GITHUB_SHA" --notes "$notes"
    ;;
  *)
    echo "the release $name is published: its files stay as they are" >&2
    exit 1
    ;;
esac
