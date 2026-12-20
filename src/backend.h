
#ifndef MIXALL_BACKEND_H
#define MIXALL_BACKEND_H

#include "ir.h"

#include <stdbool.h>
#include <stdio.h>

/* =====================================================
   Backend output
   ===================================================== */

typedef enum {
    BACKEND_OUTPUT_OBJECT,
    BACKEND_OUTPUT_ASSEMBLY
} BackendOutputKind;

/* =====================================================
   Backend options
   ===================================================== */

typedef struct {
    const char* output_path;

    BackendOutputKind output_kind;

    unsigned optimization_level;

    const char* target_triple;
    const char* cpu;

    bool emit_debug_info;
} BackendOptions;

/* =====================================================
   Backend interface
   ===================================================== */

typedef struct Backend Backend;
typedef struct BackendVTable BackendVTable;

struct BackendVTable {
    bool (*emit_module)(
        void* context,
        const IRModule* module,
        const BackendOptions* options,
        FILE* diagnostics
    );

    void (*destroy)(void* context);
};

struct Backend {
    const BackendVTable* vtable;
    void* context;
};

/* =====================================================
   Lifecycle
   ===================================================== */

Backend* backend_new(
    const BackendVTable* vtable,
    void* context
);

void backend_free(
    Backend* backend
);

/* =====================================================
   Compilation
   ===================================================== */

bool backend_emit_module(
    Backend* backend,
    const IRModule* module,
    const BackendOptions* options,
    FILE* diagnostics
);

#endif
