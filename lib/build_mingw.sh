#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "=== Building dependencies for MinGW-w64 ==="
bash "$SCRIPT_DIR/eigen/build_mingw.sh"
bash "$SCRIPT_DIR/json/build_mingw.sh"
bash "$SCRIPT_DIR/wx/build_mingw.sh"
echo "=== All MinGW dependencies installed to $SCRIPT_DIR/mingw ==="
