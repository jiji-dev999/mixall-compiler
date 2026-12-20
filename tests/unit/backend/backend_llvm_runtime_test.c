#include "backend_llvm.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* =====================================================
   Runtime test paths
   ===================================================== */

#define OBJECT_PATH "/tmp/mixall_llvm_runtime_test.o"
#define RUNNER_PATH "/tmp/mixall_llvm_runtime_runner.c"
#define EXECUTABLE_PATH "/tmp/mixall_llvm_runtime_test"

/* =====================================================
   Create C runtime runner
   ===================================================== */

static bool create_runtime_runner(void) {
    FILE* file = fopen(RUNNER_PATH, "w");

    if (!file) {
        return false;
    }

    fprintf(
        file,
        "extern int mixall_runtime_entry(void);\n"
        "\n"
        "int main(void) {\n"
        "    return mixall_runtime_entry() == 42 ? 0 : 1;\n"
        "}\n"
    );

    return fclose(file) == 0;
}

/* =====================================================
   LLVM runtime execution test
   ===================================================== */

static void test_llvm_runtime_execution(void) {
    remove(OBJECT_PATH);
    remove(RUNNER_PATH);
    remove(EXECUTABLE_PATH);

    IRModule* module = ir_module_new(
        "mixall_llvm_runtime_test"
    );

    assert(module);

    IRType* i32 = ir_type_get_primitive(
        module,
        IR_TYPE_I32
    );

    assert(i32);

    IRFunction* function = ir_function_new(
        module,
        "mixall_runtime_entry",
        i32,
        false
    );

    assert(function);

    IRBasicBlock* entry = ir_block_new(
        function,
        "entry"
    );

    assert(entry);

    IRInstruction* constant = ir_instruction_new(
        function,
        IR_OP_CONSTANT,
        i32,
        NULL,
        0,
        (IRLocation){0}
    );

    assert(constant);

    assert(ir_instruction_set_signed_constant(
        constant,
        42
    ));

    assert(ir_block_append_instruction(
        entry,
        constant
    ));

    assert(ir_block_set_return(
        entry,
        constant->result
    ));

    assert(ir_verify_module(module, stderr));

    Backend* backend = backend_llvm_new();

    assert(backend);

    BackendOptions options = {
        .output_path = OBJECT_PATH,
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .target_triple = NULL,
        .cpu = "generic",
        .emit_debug_info = false
    };

    assert(backend_emit_module(
        backend,
        module,
        &options,
        stderr
    ));

    printf("[PASS] LLVM runtime object generation\n");

    assert(create_runtime_runner());

    const char* compile_command =
        "gcc -std=c11 -Wall -Wextra -Wpedantic "
        RUNNER_PATH " "
        OBJECT_PATH " "
        "-o " EXECUTABLE_PATH;

    assert(system(compile_command) == 0);

    printf("[PASS] C ABI linking\n");

    char run_command[256];

    snprintf(
        run_command,
        sizeof(run_command),
        "%s",
        EXECUTABLE_PATH
    );

    assert(system(run_command) == 0);

    printf("[PASS] Generated function execution\n");
    printf("[PASS] Runtime return value: 42\n");

    backend_free(backend);
    ir_module_free(module);

    assert(remove(OBJECT_PATH) == 0);
    assert(remove(RUNNER_PATH) == 0);
    assert(remove(EXECUTABLE_PATH) == 0);
}

/* =====================================================
   Main
   ===================================================== */

int main(void) {
    printf("===== LLVM RUNTIME EXECUTION TESTS =====\n\n");

    test_llvm_runtime_execution();

    printf("\nAll LLVM runtime execution tests passed.\n");

    return 0;
}
