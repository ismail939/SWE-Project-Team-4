#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

mkdir -p build

SOURCE_FILES="$(find src -type f -name '*.cpp' ! -path 'tests/*' | sort)"

g++ -std=c++17 -Iinclude \
    $SOURCE_FILES \
    -o build/clinic_booking

echo "Running build/clinic_booking"
./build/clinic_booking
