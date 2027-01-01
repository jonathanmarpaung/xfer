#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TP_DIR="${ROOT_DIR}/third_party"
mkdir -p "${TP_DIR}"

clone_dep() {
  local name="$1" url="$2" ref="${3:-}"
  local dest="${TP_DIR}/${name}"
  if [ -d "${dest}" ] && [ -n "$(ls -A "${dest}" 2>/dev/null)" ]; then
    echo "[skip] ${name} already exists"
    return
  fi
  rm -rf "${dest}"
  if [ -n "${ref}" ]; then
    echo "[fetch] ${name} (${ref})"
    if ! git clone -c advice.detachedHead=false --depth 1 --branch "${ref}" "${url}" "${dest}"; then
      rm -rf "${dest}"
      echo "[error] failed to clone ${name} (${ref})" >&2
      return 1
    fi
  else
    echo "[fetch] ${name} (default branch)"
    if ! git clone -c advice.detachedHead=false --depth 1 "${url}" "${dest}"; then
      rm -rf "${dest}"
      echo "[error] failed to clone ${name}" >&2
      return 1
    fi
  fi
}

CORE_ONLY=0
for arg in "$@"; do
  [ "${arg}" = "--core-only" ] && CORE_ONLY=1
done

clone_dep "xxHash"     "https://github.com/Cyan4973/xxHash.git"                 "v0.8.2"
clone_dep "lz4"        "https://github.com/lz4/lz4.git"                         "v1.10.0"
clone_dep "monocypher" "https://github.com/LoupVaillant/Monocypher.git"         "4.0.2"
clone_dep "utest"      "https://github.com/sheredom/utest.h.git"                ""

if [ "${CORE_ONLY}" -eq 0 ]; then
  clone_dep "qrcodegen" "https://github.com/nayuki/QR-Code-generator.git"       "v1.8.0"
  clone_dep "webview"   "https://github.com/webview/webview.git"                "0.12.0"
  clone_dep "nfd"       "https://github.com/btzy/nativefiledialog-extended.git" "v1.2.1"
fi

echo "Done. Configure with: cmake --preset linux-release"
