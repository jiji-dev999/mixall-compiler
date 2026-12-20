# `.mixall` Programming Language (`.mxa`)

[![Build & Test Mixall](https://github.com/jiji-dev999/mixall-compiler/actions/workflows/ci.yml/badge.svg)](https://github.com/jiji-dev999/mixall-compiler/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/jiji-dev999/mixall-compiler?include_prereleases&label=release)](https://github.com/jiji-dev999/mixall-compiler/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
![Tests](https://img.shields.io/badge/tests-135%20passing-brightgreen)

**`.mixall`** is a programming language and compiler written in C11 with an **original, unified syntax** designed to target multiple execution runtimes (`native`, `jvm`, `dotnet`, `python`, `wasm`) from a single codebase—eliminating the cognitive load of context-switching in multi-layer projects.

Rather than abstracting away runtime semantics, `.mixall` decouples **syntax** from **execution targets and memory models** via explicit `@target` and `@mode` attributes, using `native` (C ABI) as the central interoperability hub with compile-time glue generation.

> **Current Status (`v0.1.0-alpha`):** The bootstrap compiler written in C11 is functional end-to-end for `@target(native)` (currently powered by an LLVM codegen backend alongside a decoupled custom IR), complete with generics monomorphization, a core standard library (`stdlib/`), and **135 passing tests**. Multi-runtime backends, custom native codegen options, and automatic `bind` bridge generation are on the roadmap.

---

## Core Philosophy & Architecture

Modern software often spans multiple layers—high-performance native cores, scripting layers, and managed ecosystems—forcing developers to constantly switch between C/Rust, Python, Java/C#, and JavaScript. `.mixall` solves the **syntax fragmentation problem** through four architectural pillars:

1. **One Unified Original Syntax:** Write all layers of your project in `.mxa` without mixing foreign syntaxes.
2. **Explicit `@target` & `@mode` Separation:**
   - `@target(...)` selects the compilation target (`native`, `jvm`, `dotnet`, `python`, `wasm`).
   - `@mode(...)` configures safety, typing, and memory strategy (`unsafe`/`safe`, `static_types`/`dynamic_types`, `gc`/`ownership`/`no_gc`) independently of the target.
3. **Native as the Central Hub:** Cross-target calls (e.g., a `@target(python)` unit calling a `@target(native)` core) route through the native C ABI hub.
4. **Compile-Time Glue Generation (`bind`):** Importing a unit across targets via `bind` automatically generates the required FFI/bridge code (e.g., C Extension API, JNI, P/Invoke) at compile time with zero runtime translation overhead.

---

## Language Overview

### 1. Native Core & Cross-Target Vision

```mixall
// High-performance native unit (standalone, zero external runtime dependencies)
unit core @target(native) @mode(unsafe, static_types) {
    struct Vec2 {
        x: i32,
        y: i32
    }

    define compute(v: Vec2, factor: i32) :: i32 {
        return (v.x + v.y) * factor;
    }
}

// Future multi-target layer binding directly to the native hub
unit script_layer @target(python) @mode(dynamic_types) {
    bind core.compute

    define run() :: i32 {
        return compute(Vec2 { x: 10, y: 11 }, 2);
    }
}
```

### 2. Supported Language Features (Bootstrap Compiler)

- **Explicit-Width Primitives:** `i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`, `u64`, `f32`, `f64`, `bool`, `char`, `string`.
- **Zero-Cost Generics:** Full compile-time monomorphization for generic structs, enums, and functions (`Vec<T>`, `HashMap<K, V>`, `Option<T>`, `Result<T, E>`).
- **Control Flow & Pattern Matching:** Exhaustive `match` expressions on enums and values, range-based `for .. in` loops, `while`, and scoped `unsafe { ... }` blocks for raw pointer (`*T`) operations.
- **Built-in Standard Library (`stdlib/`):** Written in `.mixall` itself, providing `Vec<T>`, `HashMap<K, V>`, `StrMap<V>`, `StringBuf`, `Option<T>`, `Result<T, E>`, and low-level modules for memory, filesystem, time, math, and I/O.

---

## Compiler Pipeline

```text
Source (.mxa)
   │
   ▼
┌──────────────┐    ┌──────────────┐    ┌──────────────────┐
│    Lexer     │───▶│    Parser    │───▶│ Monomorphizer    │
└──────────────┘    └──────────────┘    └──────────────────┘
                                                 │
                                                 ▼
┌──────────────┐    ┌──────────────┐    ┌──────────────────┐
│ LLVM Backend │◀───│  IR & Verify │◀───│ Semantic Model   │
└──────────────┘    └──────────────┘    └──────────────────┘
   │
   ▼
Native Executable / Object File (.o)  [Future: JVM / Python / .NET / WASM]
```

- `src/` — Bootstrap compiler in C11 (`lexer`, `parser`, `ast`, `monomorph`, `semantic`, `ir`, `ir_builder`, `backend_llvm`).
- `stdlib/` — Standard library implemented in `.mixall`.
- `tests/` — Manifest-driven test suite covering language rules, IR verification, LLVM codegen, C FFI, multi-file compilation, and runtime execution.

---

## Building & Running

### Prerequisites
- **GCC** or **Clang** (C11)
- **LLVM** development libraries (`llvm-config` in `PATH`)
- **Linux** (`x86_64`)

### Build the Bootstrap Compiler
```bash
gcc -std=c11 -Wall -Wextra -Wpedantic -I src \$(llvm-config --cflags) \
    src/main.c src/compiler.c src/parser.c src/ast.c src/ast_printer.c \
    src/lexer.c src/semantic.c src/monomorph.c src/semantic_model.c \
    src/ir_builder.c src/ir.c src/backend.c src/backend_llvm.c \
    \$(llvm-config --ldflags --libs core native nativecodegen --system-libs) \
    -o mixall
```

### Compile & Execute a `.mxa` Program
```bash
./mixall --emit-executable program.mxa -o program
./program
```

### Run the Test Suite (135 Tests)
```bash
./tests/tools/test-runner.sh
```

---

## Roadmap

- [x] **Bootstrap Foundation:** Lexer, EBNF Recursive-Descent Parser, Type System, Generics Monomorphization, Custom SSA-like IR + Dominance Verifier, LLVM `@target(native)` Backend, and Core `stdlib`.
- [ ] **Language Ergonomics:** `impl` method syntax (`vec.push(x)`), short-circuit boolean evaluation (`&&`, `||`), and tagged unions (enums with data payloads).
- [ ] **Project System & Cross-Target Bridges:** `mixall.toml` project manifest, global unit table, and compile-time `bind` bridge code generation.
- [ ] **Additional Runtimes:** Backends for `wasm`, `python` (C Extension API), `jvm` (JNI), and `dotnet` (P/Invoke).
- [ ] **Self-Hosting:** Rewriting the `.mixall` compiler in `.mixall` itself.

---

## License

Copyright (c) 2026. All rights reserved. *(See `LICENSE` file for details).*
