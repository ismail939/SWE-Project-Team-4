#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
cd "$ROOT_DIR"

mkdir -p build

mapfile -d '' -t SOURCE_FILES < <(
    find src -type f -name '*.cpp' ! -path 'src/main.cpp' -print0 | sort -z
)
mapfile -d '' -t TEST_FILES < <(
    find tests -type f -name '*.cpp' -print0 | sort -z
)

if [[ ${#SOURCE_FILES[@]} -eq 0 ]]; then
    echo "No source .cpp files found."
    exit 1
fi

if [[ ${#TEST_FILES[@]} -eq 0 ]]; then
    echo "No test .cpp files found."
    exit 1
fi

OBJ_DIR="build/obj"
rm -rf "$OBJ_DIR"
mkdir -p "$OBJ_DIR"
OBJ_FILES=()

echo "Compiling shared sources..."
for SRC_FILE in "${SOURCE_FILES[@]}"; do
    REL_PATH="${SRC_FILE#src/}"
    OBJ_PATH="$OBJ_DIR/${REL_PATH%.cpp}.o"
    mkdir -p "$(dirname "$OBJ_PATH")"
    g++ -std=c++17 -Wall -Wextra -Iinclude -c "$SRC_FILE" -o "$OBJ_PATH"
    OBJ_FILES+=("$OBJ_PATH")
done

FAILED_TESTS=0
PASSED_TESTS=0

for TEST_FILE in "${TEST_FILES[@]}"; do
    REL_TEST="${TEST_FILE#tests/}"
    TEST_NAME="${REL_TEST%.cpp}"
    TEST_BIN="build/tests/$TEST_NAME"
    mkdir -p "$(dirname "$TEST_BIN")"

    echo "Building $TEST_NAME"
    if g++ -std=c++17 -Wall -Wextra -Iinclude \
        "$TEST_FILE" "${OBJ_FILES[@]}" \
        -o "$TEST_BIN"; then
        echo "Running $TEST_NAME"
        STATUS=0
        if command -v timeout >/dev/null 2>&1; then
            timeout 15s "$TEST_BIN" < /dev/null || STATUS=$?
        else
            "$TEST_BIN" < /dev/null || STATUS=$?
        fi

        if [[ "$STATUS" -eq 0 ]]; then
            PASSED_TESTS=$((PASSED_TESTS + 1))
        elif [[ "$STATUS" -eq 124 ]]; then
            echo "[FAILED] $TEST_NAME timed out (possible interactive input)"
            FAILED_TESTS=$((FAILED_TESTS + 1))
        else
            echo "[FAILED] $TEST_NAME exited with a failure (status $STATUS)"
            FAILED_TESTS=$((FAILED_TESTS + 1))
        fi
    else
        echo "[FAILED] $TEST_NAME did not compile"
        FAILED_TESTS=$((FAILED_TESTS + 1))
    fi
done

echo
echo "Test summary: $PASSED_TESTS passed, $FAILED_TESTS failed."

if [[ "$FAILED_TESTS" -ne 0 ]]; then
    exit 1
fi