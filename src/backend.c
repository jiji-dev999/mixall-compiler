
#include "backend.h"

#include <stdlib.h>

/* =====================================================
   Lifecycle
   ===================================================== */

Backend* backend_new(
    const BackendVTable* vtable,
    void* context
) {
    if (!vtable || !vtable->emit_module) {
        return NULL;
    }

    Backend* backend = calloc(1, sizeof(Backend));

    if (!backend) {
        return NULL;
    }

    backend->vtable = vtable;
    backend->context = context;

    return backend;
}

void backend_free(
    Backend* backend
) {
    if (!backend) {
        return;
    }

    if (backend->vtable &&
        backend->vtable->destroy) {
        backend->vtable->destroy(backend->context);
    }

    free(backend);
}

/* =====================================================
   Compilation
   ===================================================== */

bool backend_emit_module(
    Backend* backend,
    const IRModule* module,
    const BackendOptions* options,
    FILE* diagnostics
) {
    if (!backend ||
        !backend->vtable ||
        !backend->vtable->emit_module) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[BACKEND ERROR] Invalid backend.\n"
            );
        }

        return false;
    }

    if (!module || !options) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[BACKEND ERROR] Missing module or options.\n"
            );
        }

        return false;
    }

    if (!options->output_path ||
        options->output_path[0] == '\0') {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[BACKEND ERROR] Missing output path.\n"
            );
        }

        return false;
    }

    if (options->optimization_level > 3) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[BACKEND ERROR] Invalid optimization level.\n"
            );
        }

        return false;
    }

    if (options->output_kind != BACKEND_OUTPUT_OBJECT &&
        options->output_kind != BACKEND_OUTPUT_ASSEMBLY) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[BACKEND ERROR] Invalid output kind.\n"
            );
        }

        return false;
    }

    return backend->vtable->emit_module(
        backend->context,
        module,
        options,
        diagnostics
    );
}
