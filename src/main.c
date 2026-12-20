
#include "compiler.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/wait.h>
#include <errno.h>

#define MIXALL_STDLIB_FILE_COUNT 16

static const char* MIXALL_STDLIB_FILES[] = {
    "sys/sys_libc.mxa",
    "sys/sys.mxa",
    "sys/sys_linux.mxa",
    "mem/alloc.mxa",
    "mem/ops.mxa",
    "mem/allocator.mxa",
    "io/file.mxa",
    "io/stdio.mxa",
    "io/filesystem.mxa",
    "time/time.mxa",
    "math/math.mxa",
    "collections/option.mxa",
    "collections/result.mxa",
    "collections/vec.mxa",
    "collections/string_buf.mxa",
    "collections/map.mxa"
};

static char* read_file(const char* path) {
    FILE* file = fopen(path, "rb");

    if (!file) {
        fprintf(
            stderr,
            "[ERROR] Cannot open input file: %s\n",
            path
        );
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fprintf(stderr, "[ERROR] Failed to seek input file.\n");
        fclose(file);
        return NULL;
    }

    long size = ftell(file);

    if (size < 0) {
        fprintf(stderr, "[ERROR] Failed to determine input size.\n");
        fclose(file);
        return NULL;
    }

    rewind(file);

    char* source = malloc((size_t)size + 1);

    if (!source) {
        fprintf(stderr, "[ERROR] Memory allocation failed.\n");
        fclose(file);
        return NULL;
    }

    size_t bytes_read = fread(
        source,
        1,
        (size_t)size,
        file
    );

    if (bytes_read != (size_t)size || ferror(file)) {
        fprintf(stderr, "[ERROR] Failed to read input file.\n");
        free(source);
        fclose(file);
        return NULL;
    }

    source[bytes_read] = '\0';

    fclose(file);

    return source;
}

static char* make_stdlib_path(
    const char* stdlib_directory,
    const char* relative_path
) {
    if (!stdlib_directory || !relative_path) {
        return NULL;
    }

    size_t directory_length = strlen(stdlib_directory);
    size_t relative_length = strlen(relative_path);

    bool needs_separator =
        directory_length > 0 &&
        stdlib_directory[directory_length - 1] != '/';

    size_t separator_length =
        needs_separator ? 1 : 0;

    if (directory_length >
        SIZE_MAX - relative_length - separator_length - 1) {
        return NULL;
    }

    size_t total_length =
        directory_length +
        separator_length +
        relative_length +
        1;

    char* path = malloc(total_length);

    if (!path) {
        return NULL;
    }

    memcpy(path, stdlib_directory, directory_length);

    size_t offset = directory_length;

    if (needs_separator) {
        path[offset++] = '/';
    }

    memcpy(
        path + offset,
        relative_path,
        relative_length + 1
    );

    return path;
}

static void free_sources(
    char** sources,
    size_t count
) {
    if (!sources) {
        return;
    }

    for (size_t i = 0; i < count; i++) {
        free(sources[i]);
    }

    free(sources);
}

static char* make_default_output_path(
    const char* input_path,
    BackendOutputKind output_kind,
    bool executable_mode
) {
    const char* extension =
        executable_mode
            ? ".out"
            : output_kind == BACKEND_OUTPUT_ASSEMBLY
                ? ".s"
                : ".o";

    size_t input_length = strlen(input_path);
    size_t extension_length = strlen(extension);

    const char* slash = strrchr(input_path, '/');
    const char* dot = strrchr(input_path, '.');

    size_t base_length = input_length;

    if (dot && (!slash || dot > slash)) {
        base_length = (size_t)(dot - input_path);
    }

    if (base_length > SIZE_MAX - extension_length - 1) {
        return NULL;
    }

    char* output_path = malloc(
        base_length + extension_length + 1
    );

    if (!output_path) {
        return NULL;
    }

    memcpy(output_path, input_path, base_length);

    memcpy(
        output_path + base_length,
        extension,
        extension_length + 1
    );

    return output_path;
}

static bool link_executable(
    const char* object_path,
    const char* output_path,
    FILE* diagnostics
) {
    pid_t process = fork();

    if (process < 0) {
        if (diagnostics) {
            perror("[LINKER ERROR] fork");
        }

        return false;
    }

    if (process == 0) {
        execlp(
            "gcc",
            "gcc",
            object_path,
            "-o",
            output_path,
            "-lm",
            (char*)NULL
        );

        perror("[LINKER ERROR] gcc");
        _exit(127);
    }

    int status;

    while (waitpid(process, &status, 0) < 0) {
        if (errno == EINTR) {
            continue;
        }

        if (diagnostics) {
            perror("[LINKER ERROR] waitpid");
        }

        return false;
    }

    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[LINKER ERROR] Native executable linking failed.\n"
            );
        }

        return false;
    }

    return true;
}

static void print_usage(const char* program) {
    fprintf(
        stderr,
        "Mixall Compiler\n"
        "\n"
        "Usage:\n"
        "  %s [options] <input.mxa>\n"
        "\n"
        "Options:\n"
        "  -o <file>          Set output file path\n"
        "  -c                 Emit native object file\n"
        "  -S                 Emit native assembly file\n"
        "  --emit-object      Emit native object file\n"
        "  --emit-assembly    Emit native assembly file\n"
        "  --emit-executable  Build a native executable\n"
        "  --no-stdlib        Disable automatic standard library loading\n"
        "  -h, --help         Show this help message\n"
        "\n"
        "Examples:\n"
        "  %s program.mxa\n"
        "  %s program.mxa [library.mxa ...] -o program.o\n"
        "  %s -S program.mxa [library.mxa ...] -o program.s\n"
        "  %s --emit-executable program.mxa [library.mxa ...] -o program\n",
        program,
        program,
        program,
        program,
        program
    );
}


int main(int argc, char* argv[]) {
    const char* input_paths[argc > 0 ? argc : 1];
    size_t input_count = 0;
    const char* output_path = NULL;

    BackendOutputKind output_kind =
        BACKEND_OUTPUT_OBJECT;

    bool output_kind_set = false;
    bool executable_mode = false;
    bool stdlib_enabled = true;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 ||
            strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }

        if (strcmp(argv[i], "-o") == 0) {
            if (output_path || i + 1 >= argc ||
                argv[i + 1][0] == '\0') {
                fprintf(
                    stderr,
                    "[ERROR] Invalid or repeated -o option.\n"
                );
                return 1;
            }

            output_path = argv[++i];
            continue;
        }

        if (strcmp(argv[i], "--emit-executable") == 0) {
            if (output_kind_set) {
                fprintf(
                    stderr,
                    "[ERROR] Output kind specified more than once.\n"
                );
                return 1;
            }

            executable_mode = true;
            output_kind_set = true;
            continue;
        }

        if (strcmp(argv[i], "-S") == 0 ||
            strcmp(argv[i], "--emit-assembly") == 0) {

            if (output_kind_set) {
                fprintf(
                    stderr,
                    "[ERROR] Output kind specified more than once.\n"
                );
                return 1;
            }

            output_kind = BACKEND_OUTPUT_ASSEMBLY;
            output_kind_set = true;
            continue;
        }

        if (strcmp(argv[i], "-c") == 0 ||
            strcmp(argv[i], "--emit-object") == 0) {

            if (output_kind_set) {
                fprintf(
                    stderr,
                    "[ERROR] Output kind specified more than once.\n"
                );
                return 1;
            }

            output_kind = BACKEND_OUTPUT_OBJECT;
            output_kind_set = true;
            continue;
        }

        if (strcmp(argv[i], "--no-stdlib") == 0) {
            stdlib_enabled = false;
            continue;
        }

        if (argv[i][0] == '-') {
            fprintf(
                stderr,
                "[ERROR] Unknown option: %s\n",
                argv[i]
            );

            print_usage(argv[0]);
            return 1;
        }

        input_paths[input_count++] = argv[i];
    }

    if (input_count == 0) {
        print_usage(argv[0]);
        return 1;
    }

    const char* stdlib_directory =
        getenv("MIXALL_STDLIB");

    if (!stdlib_directory || stdlib_directory[0] == '\0') {
        stdlib_directory = "stdlib";
    }

    size_t stdlib_count =
        stdlib_enabled
            ? MIXALL_STDLIB_FILE_COUNT
            : 0;

    if (input_count > SIZE_MAX - stdlib_count) {
        fprintf(
            stderr,
            "[ERROR] Too many source files.\n"
        );
        return 1;
    }

    size_t source_count =
        input_count + stdlib_count;

    const char** source_paths = NULL;
    char** allocated_stdlib_paths = NULL;
    char** sources = NULL;

    char* generated_output_path = NULL;

    char temporary_object_path[] = "/tmp/mixall-XXXXXX";

    bool temporary_object_created = false;
    bool success = false;

    int temporary_fd = -1;

    const char* backend_output_path = NULL;

    /*
     * Allocate source lists.
     */

    source_paths = calloc(
        source_count,
        sizeof(char*)
    );

    allocated_stdlib_paths = calloc(
        stdlib_count > 0 ? stdlib_count : 1,
        sizeof(char*)
    );

    sources = calloc(
        source_count,
        sizeof(char*)
    );

    if (!source_paths ||
        !allocated_stdlib_paths ||
        !sources) {

        fprintf(
            stderr,
            "[ERROR] Failed to allocate source lists.\n"
        );

        goto cleanup;
    }

    /*
     * Load standard library sources first.
     */

    for (size_t i = 0; i < stdlib_count; i++) {

        allocated_stdlib_paths[i] = make_stdlib_path(
            stdlib_directory,
            MIXALL_STDLIB_FILES[i]
        );

        if (!allocated_stdlib_paths[i]) {
            fprintf(
                stderr,
                "[ERROR] Failed to construct standard library path: %s\n",
                MIXALL_STDLIB_FILES[i]
            );

            goto cleanup;
        }

        source_paths[i] = allocated_stdlib_paths[i];
    }

    /*
     * Append user-provided source files.
     */

    for (size_t i = 0; i < input_count; i++) {
        source_paths[stdlib_count + i] =
            input_paths[i];
    }

    /*
     * Read all source files.
     */

    for (size_t i = 0; i < source_count; i++) {

        sources[i] = read_file(source_paths[i]);

        if (!sources[i]) {
            goto cleanup;
        }
    }

    /*
     * Determine output path.
     */

    if (!output_path) {
        generated_output_path = make_default_output_path(
            input_paths[0],
            output_kind,
            executable_mode
        );

        if (!generated_output_path) {
            fprintf(
                stderr,
                "[ERROR] Failed to create default output path.\n"
            );

            goto cleanup;
        }

        output_path = generated_output_path;
    }

    backend_output_path = output_path;

    /*
     * Create temporary object for executable mode.
     */

    if (executable_mode) {

        temporary_fd = mkstemp(temporary_object_path);

        if (temporary_fd < 0) {
            perror(
                "[ERROR] Failed to create temporary object file"
            );

            goto cleanup;
        }

        temporary_object_created = true;

        if (close(temporary_fd) != 0) {
            perror(
                "[ERROR] Failed to close temporary object file"
            );

            goto cleanup;
        }

        backend_output_path = temporary_object_path;
    }

    /*
     * Configure backend.
     */

    BackendOptions options = {
        .output_path = backend_output_path,
        .output_kind = output_kind,
        .optimization_level = 0,
        .target_triple = NULL,
        .cpu = "generic",
        .emit_debug_info = false
    };

    /*
     * Display compilation sources.
     */

    printf(
        "[MIXALL] Compiling %zu source file(s):\n",
        source_count
    );

    for (size_t i = 0; i < source_count; i++) {
        printf(
            "  - %s\n",
            source_paths[i]
        );
    }

    /*
     * Compile all sources together.
     */

    success = compiler_compile_sources(
        (const char* const*)sources,
        source_count,
        &options,
        stderr
    );

    /*
     * Link executable if requested.
     */

    if (success && executable_mode) {

        printf(
            "[MIXALL] Linking native executable...\n"
        );

        success = link_executable(
            temporary_object_path,
            output_path,
            stderr
        );
    }

    if (success) {
        printf(
            "[MIXALL] Compilation successful.\n"
        );

        printf(
            "[MIXALL] Output: %s\n",
            output_path
        );

        if (executable_mode) {
            printf(
                "[MIXALL] Native executable is ready.\n"
            );
        }
    } else {
        fprintf(
            stderr,
            "[MIXALL] Compilation failed.\n"
        );
    }

cleanup:

    /*
     * Remove temporary object.
     */

    if (temporary_object_created) {
        unlink(temporary_object_path);
    }

    /*
     * Free loaded source contents.
     */

    free_sources(
        sources,
        source_count
    );

    /*
     * Free allocated standard library paths.
     */

    if (allocated_stdlib_paths) {
        for (size_t i = 0; i < stdlib_count; i++) {
            free(allocated_stdlib_paths[i]);
        }
    }

    free(allocated_stdlib_paths);
    free(source_paths);

    free(generated_output_path);

    return success ? 0 : 1;
}

