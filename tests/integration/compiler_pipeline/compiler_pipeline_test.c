#include "compiler.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

/* =====================================================
   Test paths
   ===================================================== */

#define OBJECT_PATH "/tmp/mixall_pipeline_test.o"
#define RUNNER_PATH "/tmp/mixall_pipeline_runner.c"
#define EXECUTABLE_PATH "/tmp/mixall_pipeline_test"

/* =====================================================
   Mixall source program
   ===================================================== */

static const char* MIXALL_SOURCE =
    "unit core @target(native) @mode(unsafe, static_types) {\n"
    "    define mixall_pipeline_entry() :: i32 {\n"
    "        return 42;\n"
    "    }\n"
    "\n"
    "    define mixall_range_entry() :: i64 {\n"
    "        let total: i64 = 0;\n"
    "\n"
    "        for i in 0..5 {\n"
    "            total += i;\n"
    "        }\n"
    "\n"
    "        return total;\n"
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
        "extern int mixall_pipeline_entry(void);\n"
        "extern long long mixall_range_entry(void);\n"
        "\n"
        "int main(void) {\n"
        "    if (mixall_pipeline_entry() != 42) {\n"
        "        return 1;\n"
        "    }\n"
        "\n"
        "    if (mixall_range_entry() != 10) {\n"
        "        return 2;\n"
        "    }\n"
        "\n"
        "    return 0;\n"
        "}\n"
    );

    return fclose(file) == 0;
}

/* =====================================================
   Compiler Pipeline test
   ===================================================== */

static bool test_compiler_pipeline(void) {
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

    /* Compile Mixall source through the complete pipeline. */

    if (!compiler_compile_source(
            MIXALL_SOURCE,
            &options,
            stderr
        )) {
        fprintf(
            stderr,
            "[FAIL] Compiler Pipeline execution\n"
        );

        goto fail;
    }

    printf(
        "[PASS] Mixall source compilation\n"
    );

    /* Create the C runtime runner. */

    if (!create_runtime_runner()) {
        fprintf(
            stderr,
            "[FAIL] Runtime runner creation\n"
        );

        goto fail;
    }

    /* Link generated object with the C runner. */

    const char* compile_command =
        "gcc -std=c11 -Wall -Wextra -Wpedantic "
        RUNNER_PATH " "
        OBJECT_PATH " "
        "-o " EXECUTABLE_PATH;

    if (system(compile_command) != 0) {
        fprintf(
            stderr,
            "[FAIL] Native executable linking\n"
        );

        goto fail;
    }

    printf(
        "[PASS] Native executable linking\n"
    );

    /* Execute generated native code. */

    if (system(EXECUTABLE_PATH) != 0) {
        fprintf(
            stderr,
            "[FAIL] Native program execution or return value\n"
        );

        goto fail;
    }

    printf(
        "[PASS] Native program execution\n"
    );

    printf(
        "[PASS] Runtime return value: 42\n"
    );

    printf(
        "[PASS] Range loop runtime value: 10\n"
    );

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
    printf(
        "===== COMPILER PIPELINE TESTS =====\n\n"
    );

    if (!test_compiler_pipeline()) {
        printf(
            "\nCompiler Pipeline tests failed.\n"
        );

        return 1;
    }

    printf(
        "\nAll Compiler Pipeline tests passed.\n"
    );

    return 0;
}
