#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
compiler=/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++
if [[ -x "$compiler" && -z "${CXX:-}" ]]; then
  export CXX="$compiler"
  export SDKROOT="${SDKROOT:-/Applications/Xcode.app/Contents/Developer/Platforms/MacOSX.platform/Developer/SDKs/MacOSX.sdk}"
fi
if [[ -x ../playwright-browsers/webkit-2388/pw_run.sh && -z "${WEBKIT:-}" ]]; then
  export WEBKIT=../playwright-browsers/webkit-2388/pw_run.sh
fi
node --test tests/*.test.mjs
bash sites/scripts/build.sh
node sites/scripts/validate-artifact.mjs
if [[ "${1:-}" != "--core" ]]; then
  node tests/browser.mjs
fi
