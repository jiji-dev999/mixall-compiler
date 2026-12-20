#include "compiler.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>

#define OBJ_PATH "/tmp/mixall_ffi_test.o"
#define C_PATH   "/tmp/mixall_ffi_driver.c"
#define EXE_PATH "/tmp/mixall_ffi_test"

static const char* MIXALL_FFI_SRC =
    "unit ffi_lib @target(native) @mode(unsafe, static_types) {\n"
    "    extern \"C\" define c_host_double(x: i32) :: i32;\n"
    "\n"
    "    define mixall_compute_with_c(a: i32, b: i32) :: i32 {\n"
    "        return c_host_double(a) + b;\n"
    "    }\n"
    "}\n";

int main(void) {
    remove(OBJ_PATH);
    remove(C_PATH);
    remove(EXE_PATH);

    BackendOptions opts = {
        .output_path = OBJ_PATH,
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .cpu = "generic"
    };

    if (!compiler_compile_source(MIXALL_FFI_SRC, &opts, stderr)) {
        return 1;
    }

    FILE* f = fopen(C_PATH, "w");
    if (!f) return 1;
    fprintf(
        f,
        "extern int mixall_compute_with_c(int a, int b);\n"
        "int c_host_double(int x) { return x * 2; }\n"
        "int main(void) {\n"
        "    return mixall_compute_with_c(15, 12) == 42 ? 0 : 1;\n"
        "}\n"
    );
    fclose(f);

    if (system("gcc -std=c11 " C_PATH " " OBJ_PATH " -o " EXE_PATH) != 0) {
        return 1;
    }

    int rc = system(EXE_PATH);
    remove(OBJ_PATH);
    remove(C_PATH);
    remove(EXE_PATH);
    return rc == 0 ? 0 : 1;
}
