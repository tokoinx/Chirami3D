#!/bin/bash
# Downloads Chirami3D and starts its installer:
#   /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/tokoinx/Chirami3D/main/get.sh)"
set -euo pipefail

main() {
  if [[ "$(uname)" != "Darwin" ]]; then echo "Chirami3D runs on macOS only."; exit 1; fi
  work="$(mktemp -d)"
  trap 'rm -rf "$work"' EXIT
  curl -fsSL "https://github.com/tokoinx/Chirami3D/archive/refs/heads/${CHIRAMI3D_BRANCH:-main}.tar.gz" | tar -xz -C "$work" --strip-components 1
  bash "$work/install.sh" "$@"
}

main "$@" # last line, so that a partial download runs nothing
