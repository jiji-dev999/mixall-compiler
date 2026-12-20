#!/usr/bin/env bash

set -uo pipefail

ROOT_DIR="$(
    cd "$(dirname "${BASH_SOURCE[0]}")/../.." &&
    pwd
)"

MANIFEST="$ROOT_DIR/tests/manifest/cases.tsv"
REPORT_DIR="$ROOT_DIR/reports"
LOG_DIR="$REPORT_DIR/logs"
BUILD_SCRIPT="$ROOT_DIR/tests/tools/build-test.sh"

TEMP_DIR=""
PARSER_TEST=""
PARSER_BUILD_STATUS="not_built"

LIBMIXALL=""
LIBMIXALL_BUILD_STATUS="not_built"

MIXALL_BIN=""
MIXALL_BUILD_STATUS="not_built"

TOTAL=0
PASSED=0
FAILED=0

if [[ -t 1 && -z "${NO_COLOR:-}" ]]; then
    COLOR_RESET=$'\033[0m'
    COLOR_GREEN=$'\033[1;32m'
    COLOR_RED=$'\033[1;31m'
    COLOR_YELLOW=$'\033[1;33m'
else
    COLOR_RESET=''
    COLOR_GREEN=''
    COLOR_RED=''
    COLOR_YELLOW=''
fi

print_usage() {
    printf '%s\n' \
        "Mixall Test Runner" \
        "" \
        "Usage:" \
        "  ./tests/tools/test-runner.sh" \
        "  ./tests/tools/test-runner.sh --manifest <file>" \
        "  ./tests/tools/test-runner.sh --help"
}

cleanup() {
    if [[ -n "$TEMP_DIR" ]]; then
        rm -rf -- "$TEMP_DIR"
    fi
}

fail() {
    printf '%b[ERROR]%b %s\n' \
        "$COLOR_RED" "$COLOR_RESET" "$1" >&2
    exit 1
}

build_language_engine() {
    local log_file="$1"

    if [[ "$PARSER_BUILD_STATUS" == "built" ]]; then
        return 0
    fi

    if [[ "$PARSER_BUILD_STATUS" == "failed" ]]; then
        printf '%s\n' \
            "[ERROR] Language engine build previously failed." \
            >> "$log_file"
        return 1
    fi

    printf '%s\n' "[BUILD] Language test engine" >> "$log_file"

    if (
        cd "$ROOT_DIR" &&
        gcc -std=c11 -Wall -Wextra -Wpedantic \
            -I src \
            tests/unit/parser/parser_test.c \
            src/parser.c \
            src/ast.c \
            src/ast_printer.c \
            src/lexer.c \
            src/semantic.c \
            src/semantic_model.c \
            -o "$PARSER_TEST"
    ) >> "$log_file" 2>&1; then

        PARSER_BUILD_STATUS="built"
        return 0
    fi

    PARSER_BUILD_STATUS="failed"

    printf '%s\n' \
        "[ERROR] Failed to build language test engine." \
        >> "$log_file"

    return 1
}

build_compiler_lib() {
    local log_file="$1"

    if [[ "$LIBMIXALL_BUILD_STATUS" == "built" ]]; then
        return 0
    fi

    if [[ "$LIBMIXALL_BUILD_STATUS" == "failed" ]]; then
        printf '%s\n' \
            "[ERROR] Static compiler library build previously failed." \
            >> "$log_file"
        return 1
    fi

    printf '%s\n' "[BUILD] Static compiler library (once)" >> "$log_file"

    if (
        cd "$ROOT_DIR" &&
        "$BUILD_SCRIPT" --lib "$LIBMIXALL" "$TEMP_DIR/objs"
    ) >> "$log_file" 2>&1; then
        LIBMIXALL_BUILD_STATUS="built"
        return 0
    fi

    LIBMIXALL_BUILD_STATUS="failed"

    printf '%s\n' \
        "[ERROR] Failed to build static compiler library." \
        >> "$log_file"

    return 1
}

build_mixall_binary() {
    local log_file="$1"

    if [[ "$MIXALL_BUILD_STATUS" == "built" ]]; then
        return 0
    fi

    if [[ "$MIXALL_BUILD_STATUS" == "failed" ]]; then
        printf '%s\n' \
            "[ERROR] Mixall compiler binary build previously failed." \
            >> "$log_file"
        return 1
    fi

    if ! build_compiler_lib "$log_file"; then
        MIXALL_BUILD_STATUS="failed"
        return 1
    fi

    printf '%s\n' "[BUILD] Mixall compiler binary (once)" >> "$log_file"

    if (
        cd "$ROOT_DIR" &&
        "$BUILD_SCRIPT" --compiler "$MIXALL_BIN" "$LIBMIXALL"
    ) >> "$log_file" 2>&1; then
        MIXALL_BUILD_STATUS="built"
        return 0
    fi

    MIXALL_BUILD_STATUS="failed"

    printf '%s\n' \
        "[ERROR] Failed to build Mixall compiler binary." \
        >> "$log_file"

    return 1
}

run_language_test() {
    local source="$1"
    local log_file="$2"

    if ! build_language_engine "$log_file"; then
        return 125
    fi

    if (
        cd "$ROOT_DIR" &&
        "$PARSER_TEST" "$source"
    ) >> "$log_file" 2>&1; then
        return 0
    else
        return $?
    fi
}

run_compiled_test() {
    local source="$1"
    local binary="$2"
    local log_file="$3"

    if ! build_compiler_lib "$log_file"; then
        return 125
    fi

    printf '[BUILD] %s\n' "$source" >> "$log_file"

    if ! (
        cd "$ROOT_DIR" &&
        "$BUILD_SCRIPT" "$source" "$binary" "$LIBMIXALL"
    ) >> "$log_file" 2>&1; then

        printf '%s\n' \
            "[ERROR] Test build failed." \
            >> "$log_file"

        return 125
    fi

    printf '%s\n' "[RUN] Executing test binary" >> "$log_file"

    if "$binary" >> "$log_file" 2>&1; then
        return 0
    else
        return $?
    fi
}

run_runtime_test() {
    local source="$1"
    local binary="$2"
    local log_file="$3"

    if ! build_mixall_binary "$log_file"; then
        return 125
    fi

    printf '[COMPILE] %s\n' "$source" >> "$log_file"

    if ! (
        cd "$ROOT_DIR" &&
        "$MIXALL_BIN" --emit-executable "$source" -o "$binary"
    ) >> "$log_file" 2>&1; then

        printf '%s\n' \
            "[ERROR] Runtime test compilation failed." \
            >> "$log_file"

        return 125
    fi

    printf '%s\n' "[RUN] Executing runtime binary" >> "$log_file"

    if "$binary" >> "$log_file" 2>&1; then
        return 0
    else
        return $?
    fi
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --manifest)
            [[ $# -ge 2 ]] || fail "Missing manifest path."
            MANIFEST="$2"
            shift 2
            ;;

        --help|-h)
            print_usage
            exit 0
            ;;

        *)
            fail "Unknown argument: $1"
            ;;
    esac
done

[[ -f "$MANIFEST" ]] ||
    fail "Manifest not found: $MANIFEST"

[[ -f "$BUILD_SCRIPT" ]] ||
    fail "Build script not found: $BUILD_SCRIPT"

mkdir -p "$LOG_DIR" ||
    fail "Cannot create report directories."

TEMP_DIR="$(mktemp -d)" ||
    fail "Cannot create temporary directory."

trap cleanup EXIT

PARSER_TEST="$TEMP_DIR/parser_test"
LIBMIXALL="$TEMP_DIR/libmixall.a"
MIXALL_BIN="$TEMP_DIR/mixall"

REPORT_FILE="$REPORT_DIR/test-results.tsv"

printf '%s\n' "===== MIXALL TEST RUNNER ====="

printf '%s\n' \
    "id	category	type	source	expected_status	expected_exit	actual_exit	result" \
    > "$REPORT_FILE"

printf '\n%s\n' "===== RUNNING TEST CASES ====="

while IFS=$'\t' read -r \
    id category type source expected_status expected_exit extra ||
    [[ -n "${id:-}" ]]
do
    [[ -z "${id:-}" ]] && continue
    [[ "$id" == "id" ]] && continue
    [[ "$id" == \#* ]] && continue

    TOTAL=$((TOTAL + 1))

    LOG_FILE="$LOG_DIR/$id.log"
    BINARY="$TEMP_DIR/test_$TOTAL"

    : > "$LOG_FILE"

    printf '\n[%s] %s\n' "$TOTAL" "$id"

    result="FAIL"
    actual_exit=125

    if [[ -n "${extra:-}" ||
          -z "${category:-}" ||
          -z "${type:-}" ||
          -z "${source:-}" ||
          -z "${expected_status:-}" ||
          -z "${expected_exit:-}" ]]; then

        printf '%s\n' \
            "[ERROR] Invalid manifest row." \
            > "$LOG_FILE"

    elif [[ "$expected_status" != "pass" &&
            "$expected_status" != "fail" ]]; then

        printf '%s\n' \
            "[ERROR] Invalid expected status." \
            > "$LOG_FILE"

    elif [[ "$expected_exit" != "0" &&
            "$expected_exit" != "1" ]]; then

        printf '%s\n' \
            "[ERROR] Invalid expected exit code." \
            > "$LOG_FILE"

    elif [[ ! -f "$ROOT_DIR/$source" ]]; then

        printf '[ERROR] Source file not found: %s\n' \
            "$source" > "$LOG_FILE"

    else

        case "$type" in

            language)
                if [[ "$source" != tests/language/testcases/*.mxa ]]; then
                    printf '%s\n' \
                        "[ERROR] Invalid language test path." \
                        > "$LOG_FILE"
                else
                    run_language_test "$source" "$LOG_FILE"
                    actual_exit=$?
                fi
                ;;

            unit)
                if [[ "$source" != tests/unit/*.c &&
                      "$source" != tests/unit/*/*.c ]]; then

                    printf '%s\n' \
                        "[ERROR] Invalid unit test path." \
                        > "$LOG_FILE"
                else
                    run_compiled_test \
                        "$source" \
                        "$BINARY" \
                        "$LOG_FILE"

                    actual_exit=$?
                fi
                ;;

            integration)
                if [[ "$source" != tests/integration/*.c &&
                      "$source" != tests/integration/*/*.c ]]; then

                    printf '%s\n' \
                        "[ERROR] Invalid integration test path." \
                        > "$LOG_FILE"
                else
                    run_compiled_test \
                        "$source" \
                        "$BINARY" \
                        "$LOG_FILE"

                    actual_exit=$?
                fi
                ;;

            runtime)
                if [[ "$source" != tests/runtime/*.mxa &&
                      "$source" != tests/runtime/*/*.mxa ]]; then
                    printf '%s\n' \
                        "[ERROR] Invalid runtime test path." \
                        > "$LOG_FILE"
                else
                    run_runtime_test \
                        "$source" \
                        "$BINARY" \
                        "$LOG_FILE"

                    actual_exit=$?
                fi
                ;;

            *)
                printf '[ERROR] Unsupported test type: %s\n' \
                    "$type" > "$LOG_FILE"
                ;;
        esac
    fi

    if [[ "$actual_exit" == "$expected_exit" ]] &&
       {
           [[ "$expected_status" == "pass" && "$actual_exit" == "0" ]] ||
           [[ "$expected_status" == "fail" && "$actual_exit" == "1" ]]
       }; then

        result="PASS"
    fi

    if [[ "$result" == "PASS" ]]; then
        PASSED=$((PASSED + 1))

        printf '%b[PASS]%b %s\n' \
            "$COLOR_GREEN" "$COLOR_RESET" "$id"
    else
        FAILED=$((FAILED + 1))

        printf '%b[FAIL]%b %s\n' \
            "$COLOR_RED" "$COLOR_RESET" "$id"

        printf '       Log: %s\n' "$LOG_FILE"
    fi

    printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$id" \
        "$category" \
        "$type" \
        "$source" \
        "$expected_status" \
        "$expected_exit" \
        "$actual_exit" \
        "$result" \
        >> "$REPORT_FILE"

done < "$MANIFEST"

printf '\n%s\n' "===== TEST SUMMARY ====="

printf 'Total:  %s\n' "$TOTAL"
printf '%bPassed: %s%b\n' \
    "$COLOR_GREEN" "$PASSED" "$COLOR_RESET"

if [[ "$FAILED" -gt 0 ]]; then
    printf '%bFailed: %s%b\n' \
        "$COLOR_RED" "$FAILED" "$COLOR_RESET"
else
    printf '%bFailed: %s%b\n' \
        "$COLOR_YELLOW" "$FAILED" "$COLOR_RESET"
fi

printf '\n%s\n' "===== REPORTS ====="
printf 'Results: %s\n' "$REPORT_FILE"
printf 'Logs:    %s\n' "$LOG_DIR"

if [[ "$FAILED" -gt 0 ]]; then
    exit 1
fi

exit 0
