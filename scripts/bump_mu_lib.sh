#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
MUGFX="$ROOT/mugfx"

OLD_REV="$(git -C "$MUGFX/mu_lib" rev-parse --short HEAD)"
git -C "$MUGFX" submodule update --remote mu_lib
NEW_REV="$(git -C "$MUGFX/mu_lib" rev-parse --short HEAD)"

echo "mugfx/mu_lib: $OLD_REV -> $NEW_REV"
if [[ "$OLD_REV" != "$NEW_REV" ]]; then
    echo "Next: make syntax && make test"
    echo "To pin in mugfx: git -C mugfx add mu_lib && git -C mugfx commit -m 'Bump mu_lib to $NEW_REV'"
fi
