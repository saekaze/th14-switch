#!/bin/bash
# Fetch the TH14 runtime the Switch build is made from: eagler-touhou at
# UPSTREAM_COMMIT (ports/th14 and the shared headers it includes), then apply
# scripts/apply_native.py. No game content is downloaded.
#
# Usage: scripts/fetch_upstream.sh
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="${ROOT}/upstream"
if [ ! -d "${DEST}/.git" ]; then git init -q "${DEST}"; git -C "${DEST}" remote add origin https://github.com/Ritosa2333/eagler-touhou.git; fi
git -C "${DEST}" config core.sparseCheckout true
printf '%s\n' /ports/th14/runtimes/ /common/include/ /common/third_party/imgui/ /common/browser/ /common/LICENSE \
    > "${DEST}/.git/info/sparse-checkout"
git -C "${DEST}" fetch -q --depth 1 --filter=blob:none origin "$(tr -d ' \n' < "${ROOT}/UPSTREAM_COMMIT")"
git -C "${DEST}" checkout -q --force FETCH_HEAD
python3 "${ROOT}/scripts/apply_native.py" "${DEST}/ports/th14/runtimes/th12"
echo "sources ready"
