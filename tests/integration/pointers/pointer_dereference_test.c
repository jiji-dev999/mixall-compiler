#include "compiler.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

/* =====================================================
   Test paths
   ===================================================== */

#define OBJECT_PATH "/tmp/mixall_pointer_test.o"
#define RUNNER_PATH "/tmp/mixall_pointer_runner.c"
#define EXECUTABLE_PATH "/tmp/mixall_pointer_test"

/* =====================================================
   Mixall source
   ===================================================== */

static const char* MIXALL_SOURCE =
    "unit PointerDereferenceRuntime "
    "@target(native) @mode(unsafe, static_types) {\n"
    "\n"
    "    define mixall_pointer_entry() :: i32 {\n"
    "        let value: i32 = 21;\n"
    "        let pointer: *i32 = &value;\n"
    "\n"
    "        return *pointer * 2;\n"
    "    }\n"
    "}\n";

/* =====================================================
   C runtime runner
   ===================================================== */

static bool create_runtime_runner(void) {
    FILE* file = fopen(RUNNER_PATH, "w");

    if (!file) {
        return false;
    }

    fprintf(
        file,
        "extern int mixall_pointer_entry(void);\n"
        "\n"
        "int main(void) {\n"
        "    return mixall_pointer_entry() == 42 ? 0 : 1;\n"
        "}\n"
    );

    return fclose(file) == 0;
}

/* =====================================================
   Pointer dereference integration test
   ===================================================== */

static bool test_pointer_dereference(void) {
    remove(OBJECT_PATH);
    remove(RUNNER_PATH);
    remove(EXECUTABLE_PATH);

    BackendOptions options = {
        .output_path = OBJECT_PATH,
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .target_triple = NULL,
        .cpu = "generic",
        .emit_debug_info = false
    };

    if (!compiler_compile_source(
            MIXALL_SOURCE,
            &options,
            stderr
        )) {

        fprintf(stderr,
            "[FAIL] Pointer source compilation\n");

        goto fail;
    }

    printf("[PASS] Pointer source compilation\n");

    if (!create_runtime_runner()) {
        fprintf(stderr,
            "[FAIL] Runtime runner creation\n");

        goto fail;
    }

    const char* compile_command =
        "gcc -std=c11 -Wall -Wextra -Wpedantic "
        RUNNER_PATH " "
        OBJECT_PATH " "
        "-o " EXECUTABLE_PATH;

    if (system(compile_command) != 0) {
        fprintf(stderr,
            "[FAIL] Native executable linking\n");

        goto fail;
    }

    printf("[PASS] Native executable linking\n");

    if (system(EXECUTABLE_PATH) != 0) {
        fprintf(stderr,
            "[FAIL] Pointer dereference execution\n");

        goto fail;
    }

    printf("[PASS] Pointer dereference runtime value: 42\n");

    remove(OBJECT_PATH);
    remove(RUNNER_PATH);
    remove(EXECUTABLE_PATH);

    return true;

fail:
    remove(OBJECT_PATH);
    remove(RUNNER_PATH);
    remove(EXECUTABLE_PATH);

    return false;
}

/* =====================================================
   Entry point
   ===================================================== */

int main(void) {
    printf("===== POINTER DEREFERENCE TEST =====\n\n");

    if (!test_pointer_dereference()) {
        printf("\nPointer dereference test failed.\n");
        return 1;
    }

    printf("\nPointer dereference test passed.\n");

    return 0;
}
