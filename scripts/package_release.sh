#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$REPO_ROOT"

VERSION="${1:-1.0.0}"
DIST_DIR="$REPO_ROOT/dist"
ARCHIVE_NAME="Elevator-Control-System-v${VERSION}.tar.gz"

echo "=== [1/4] Configuring and building (C++17, -Wall -Wextra -pedantic) ==="
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j"$(nproc)"

echo "=== [2/4] Running all CTest suites ==="
ctest --test-dir build --output-on-failure

echo "=== [3/4] Running Qt6 headless GUI smoke check ==="
./build/elevator_sim --headless-check

echo "=== [4/4] Creating clean release archive: dist/${ARCHIVE_NAME} ==="
mkdir -p "$DIST_DIR"
rm -f "$DIST_DIR/$ARCHIVE_NAME"
tar \
  --exclude="./build" \
  --exclude="./dist" \
  --exclude="./data/*.db*" \
  --exclude="./.git" \
  -czf "$DIST_DIR/$ARCHIVE_NAME" \
  .

ls -lh "$DIST_DIR/$ARCHIVE_NAME"
echo "Release package ready at: dist/${ARCHIVE_NAME}"
