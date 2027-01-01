#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
cd "$ROOT_DIR"

mkdir -p build

mapfile -d '' -t SOURCE_FILES < <(
    find src -type f -name '*.cpp' -print0 | sort -z
)

if [[ ${#SOURCE_FILES[@]} -eq 0 ]]; then
    echo "No source .cpp files found."
    exit 1
fi

g++ -std=c++17 -Wall -Wextra -Iinclude \
    "${SOURCE_FILES[@]}" \
    -o build/clinic_booking

echo "Running build/clinic_booking"
exec ./build/clinic_booking