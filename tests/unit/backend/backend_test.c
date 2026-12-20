
#include "backend.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

/* =====================================================
   Mock backend
   ===================================================== */

typedef struct {
    size_t emit_calls;
    size_t destroy_calls;
} MockBackendState;

static bool mock_emit_module(
    void* context,
    const IRModule* module,
    const BackendOptions* options,
    FILE* diagnostics
) {
    MockBackendState* state = context;

    if (!state || !module || !options) {
        return false;
    }

    if (!module->name || !options->output_path) {
        return false;
    }

    state->emit_calls++;

    (void)diagnostics;

    return true;
}

static void mock_destroy(
    void* context
) {
    MockBackendState* state = context;

    if (state) {
        state->destroy_calls++;
    }
}

static const BackendVTable MOCK_BACKEND_VTABLE = {
    .emit_module = mock_emit_module,
    .destroy = mock_destroy
};

/* =====================================================
   Tests
   ===================================================== */

static void test_backend_creation(void) {
    MockBackendState state = {0};

    Backend* backend = backend_new(
        &MOCK_BACKEND_VTABLE,
        &state
    );

    assert(backend != NULL);

    backend_free(backend);

    assert(state.destroy_calls == 1);

    printf("[PASS] Backend creation and destruction\n");
}

static void test_backend_emission(void) {
    MockBackendState state = {0};

    Backend* backend = backend_new(
        &MOCK_BACKEND_VTABLE,
        &state
    );

    assert(backend != NULL);

    IRModule* module = ir_module_new("backend_test");

    assert(module != NULL);

    BackendOptions options = {
        .output_path = "test.o",
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .target_triple = NULL,
        .cpu = NULL,
        .emit_debug_info = false
    };

    assert(
        backend_emit_module(
            backend,
            module,
            &options,
            stderr
        )
    );

    assert(state.emit_calls == 1);

    ir_module_free(module);
    backend_free(backend);

    assert(state.destroy_calls == 1);

    printf("[PASS] Backend module emission\n");
}

static void test_backend_validation(void) {
    MockBackendState state = {0};

    Backend* backend = backend_new(
        &MOCK_BACKEND_VTABLE,
        &state
    );

    assert(backend != NULL);

    IRModule* module = ir_module_new("validation_test");

    assert(module != NULL);

    BackendOptions options = {
        .output_path = "test.o",
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 4,
        .target_triple = NULL,
        .cpu = NULL,
        .emit_debug_info = false
    };

    assert(
        !backend_emit_module(
            backend,
            module,
            &options,
            NULL
        )
    );

    assert(state.emit_calls == 0);

    options.optimization_level = 0;
    options.output_path = "";

    assert(
        !backend_emit_module(
            backend,
            module,
            &options,
            NULL
        )
    );

    assert(state.emit_calls == 0);

    assert(
        !backend_emit_module(
            backend,
            NULL,
            &options,
            NULL
        )
    );

    ir_module_free(module);
    backend_free(backend);

    printf("[PASS] Backend input validation\n");
}

static void test_backend_invalid_vtable(void) {
    Backend* backend = backend_new(NULL, NULL);

    assert(backend == NULL);

    BackendVTable invalid_vtable = {
        .emit_module = NULL,
        .destroy = NULL
    };

    backend = backend_new(&invalid_vtable, NULL);

    assert(backend == NULL);

    printf("[PASS] Invalid backend rejection\n");
}

int main(void) {
    printf("===== MIXALL BACKEND TESTS =====\n\n");

    test_backend_creation();
    test_backend_emission();
    test_backend_validation();
    test_backend_invalid_vtable();

    printf("\n===== ALL BACKEND TESTS PASSED =====\n");

    return 0;
}
