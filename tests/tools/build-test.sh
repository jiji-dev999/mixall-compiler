#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT_DIR"

COMMON_FLAGS=(
    -std=c11
    -Wall
    -Wextra
    -Wpedantic
    -I src
)

COMPILER_SOURCES=(
    src/compiler.c
    src/parser.c
    src/ast.c
    src/ast_printer.c
    src/lexer.c
    src/semantic.c
    src/monomorph.c
    src/semantic_model.c
    src/ir_builder.c
    src/ir.c
    src/backend.c
    src/backend_llvm.c
)

get_llvm_cflags() {
    llvm-config --cflags
}

get_llvm_ldflags() {
    llvm-config --ldflags --libs core native nativecodegen --system-libs
}

case "${1:-}" in
    --lib)
        OUT_LIB="$2"
        OBJ_DIR="$3"
        mkdir -p "$OBJ_DIR"
        llvm_cflags="$(get_llvm_cflags)"
        for src in "${COMPILER_SOURCES[@]}"; do
            gcc "${COMMON_FLAGS[@]}" $llvm_cflags -c "$src" \
                -o "$OBJ_DIR/$(basename "${src%.c}.o")"
        done
        ar rcs "$OUT_LIB" "$OBJ_DIR"/*.o
        ;;

    --compiler)
        OUT_BIN="$2"
        LIBMIXALL="$3"
        llvm_cflags="$(get_llvm_cflags)"
        llvm_ldflags="$(get_llvm_ldflags)"
        gcc "${COMMON_FLAGS[@]}" $llvm_cflags src/main.c \
            "$LIBMIXALL" $llvm_ldflags -o "$OUT_BIN"
        ;;

    tests/unit/*/*.c|tests/integration/*/*.c)
        SOURCE="$1"
        OUTPUT="$2"
        LIBMIXALL="${3:-}"
        llvm_cflags="$(get_llvm_cflags)"
        llvm_ldflags="$(get_llvm_ldflags)"
        if [[ -n "$LIBMIXALL" && -f "$LIBMIXALL" ]]; then
            gcc "${COMMON_FLAGS[@]}" $llvm_cflags "$SOURCE" \
                "$LIBMIXALL" $llvm_ldflags -o "$OUTPUT"
        else
            gcc "${COMMON_FLAGS[@]}" $llvm_cflags "$SOURCE" \
                "${COMPILER_SOURCES[@]}" $llvm_ldflags -o "$OUTPUT"
        fi
        ;;

    *)
        printf '[ERROR] Invalid build target or source: %s\n' "${1:-}" >&2
        exit 2
        ;;
esac
