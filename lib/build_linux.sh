#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "=== Building header-only dependencies for Linux ==="
bash "$SCRIPT_DIR/eigen/build_linux.sh"
bash "$SCRIPT_DIR/json/build_linux.sh"
echo "=== All Linux dependencies installed to $SCRIPT_DIR/linux ==="
echo "Note: wxWidgets 3.2+ is provided by the system package (wx-config / libwxgtk3.2-dev)."
