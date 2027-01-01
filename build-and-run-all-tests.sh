#!/usr/bin/env bash

set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

mkdir -p build

rm -f build/clinic_booking

SOURCE_FILES=$(find src -type f -name '*.cpp' ! -path 'src/main.cpp' | sort)
TEST_FILES=$(find tests -type f -name '*.cpp' | sort)

if [[ -z "$TEST_FILES" ]]; then
    echo "No test .cpp files found."
    exit 1
fi

FAILED_TESTS=0
PASSED_TESTS=0

for TEST_FILE in $TEST_FILES; do
    TEST_NAME="$(basename "$TEST_FILE" .cpp)"
    echo "Building $TEST_NAME"
    if g++ -std=c++17 -Iinclude \
        $SOURCE_FILES "$TEST_FILE" \
        -o "build/$TEST_NAME"; then
        echo "Running $TEST_NAME"
        if "./build/$TEST_NAME"; then
            PASSED_TESTS=$((PASSED_TESTS + 1))
        else
            echo "[FAILED] $TEST_NAME exited with a failure"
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
