#include "compiler.h"
#include <stdio.h>
#include <stdlib.h>

#define OBJ_PATH "/tmp/mixall_multifile_test.o"
#define C_PATH   "/tmp/mixall_multifile_driver.c"
#define EXE_PATH "/tmp/mixall_multifile_test"

static const char* UNIT_MATH =
    "unit MathHelper @target(native) @mode(unsafe, static_types) {\n"
    "    struct Pair { a: i32, b: i32 }\n"
    "    define sum_pair(p: Pair) :: i32 {\n"
    "        return p.a + p.b;\n"
    "    }\n"
    "}\n";

static const char* UNIT_APP =
    "unit MainApp @target(native) @mode(unsafe, static_types) {\n"
    "    define run_app() :: i32 {\n"
    "        let p: Pair = Pair { a: 19, b: 23 };\n"
    "        return sum_pair(p);\n"
    "    }\n"
    "}\n";

int main(void) {
    remove(OBJ_PATH);
    remove(C_PATH);
    remove(EXE_PATH);

    const char* sources[] = { UNIT_MATH, UNIT_APP };
    BackendOptions opts = {
        .output_path = OBJ_PATH,
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .cpu = "generic"
    };

    if (!compiler_compile_sources(sources, 2, &opts, stderr)) {
        return 1;
    }

    FILE* f = fopen(C_PATH, "w");
    if (!f) return 1;
    fprintf(
        f,
        "extern int run_app(void);\n"
        "int main(void) { return run_app() == 42 ? 0 : 1; }\n"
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
