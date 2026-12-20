#include "compiler.h"

#include "parser.h"
#include "semantic.h"
#include "ir_builder.h"
#include "backend_llvm.h"
#include "monomorph.h"

#include <stdio.h>
#include <stdlib.h>

/* =====================================================
   Compiler Pipeline
   ===================================================== */

bool compiler_compile_sources(
    const char* const* sources,
    size_t source_count,
    const BackendOptions* options,
    FILE* diagnostics
) {
    if (!sources || source_count == 0 || !options) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Invalid sources or options.\n"
            );
        }

        return false;
    }

    for (size_t i = 0; i < source_count; i++) {
        if (!sources[i]) {
            if (diagnostics) {
                fprintf(
                    diagnostics,
                    "[COMPILER ERROR] Source %zu is null.\n",
                    i + 1
                );
            }

            return false;
        }
    }

    bool success = false;

    AstProgram* program = ast_program_new();

    if (!program) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to create AST program.\n"
            );
        }

        return false;
    }

    AstUnit** unit_tail = &program->units;

    SemanticAnalyzer analyzer = {0};
    bool semantic_initialized = false;

    IRModule* module = NULL;
    IRBuilder* builder = NULL;

    Backend* backend = NULL;

    /* -------------------------------------------------
       1. Parse and aggregate all source files
       ------------------------------------------------- */

    for (size_t i = 0; i < source_count; i++) {
        Parser parser = {0};

        parser_init(&parser, sources[i]);

        AstProgram* parsed_program = parser_parse(&parser);

        if (!parsed_program || parser_has_error(&parser)) {
            if (diagnostics) {
                fprintf(
                    diagnostics,
                    "[COMPILER ERROR] Parsing source %zu failed (%zu errors).\n",
                    i + 1,
                    parser_error_count(&parser)
                );
            }

            ast_program_free(parsed_program);
            parser_destroy(&parser);

            goto cleanup;
        }

        /*
         * Transfer ownership of parsed units into
         * the unified AST program.
         */

        if (parsed_program->units) {
            *unit_tail = parsed_program->units;

            while (*unit_tail) {
                unit_tail = &(*unit_tail)->next;
            }

            parsed_program->units = NULL;
        }

        ast_program_free(parsed_program);
        parser_destroy(&parser);
    }

    {
        size_t unit_count = 0;
        for (AstUnit* u = program->units; u; u = u->next) {
            unit_count++;
        }

        if (unit_count > 0) {
            AstUnit** unit_array = calloc(unit_count, sizeof(AstUnit*));
            if (!unit_array) {
                goto cleanup;
            }

            size_t idx = 0;
            for (AstUnit* u = program->units; u; u = u->next) {
                unit_array[idx++] = u;
            }

            bool mono_ok = monomorphize_units(unit_array, unit_count);
            free(unit_array);

            if (!mono_ok) {
                if (diagnostics) {
                    fprintf(
                        diagnostics,
                        "[COMPILER ERROR] Generic monomorphization failed.\n"
                    );
                }
                goto cleanup;
            }
        }
    }

    /* -------------------------------------------------
       2. Semantic Analysis
       ------------------------------------------------- */

    semantic_init(
        &analyzer,
        program,
        diagnostics
    );

    semantic_initialized = true;

    if (!analyzer.model ||
        !semantic_analyze(&analyzer)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Semantic analysis failed (%zu errors).\n",
                semantic_error_count(&analyzer)
            );
        }

        goto cleanup;
    }

    /* -------------------------------------------------
       3. IR Module Creation
       ------------------------------------------------- */

    module = ir_module_new("mixall");

    if (!module) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to create IR module.\n"
            );
        }

        goto cleanup;
    }

    /* -------------------------------------------------
       4. IR Builder
       ------------------------------------------------- */

    builder = ir_builder_new(
        module,
        analyzer.model,
        program
    );

    if (!builder) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to create IR Builder.\n"
            );
        }

        goto cleanup;
    }

    /* Build aggregate types first. */

    if (!ir_builder_build_aggregate_types(builder)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to build aggregate IR types.\n"
            );
        }

        goto cleanup;
    }

    /* Build function declarations and signatures. */

    if (!ir_builder_build_function_signatures(builder)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to build IR function signatures.\n"
            );
        }

        goto cleanup;
    }

    /* Create function entry blocks. */

    if (!ir_builder_build_function_entries(builder)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to build IR function entries.\n"
            );
        }

        goto cleanup;
    }

    /* Lower function bodies into IR. */

    if (!ir_builder_build_function_bodies(builder)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to build IR function bodies.\n"
            );
        }

        goto cleanup;
    }

    /* -------------------------------------------------
       5. IR Verification
       ------------------------------------------------- */

    if (!ir_verify_module(module, diagnostics)) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] IR verification failed.\n"
            );
        }

        goto cleanup;
    }

    /* -------------------------------------------------
       6. LLVM Backend
       ------------------------------------------------- */

    backend = backend_llvm_new();

    if (!backend) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Failed to initialize LLVM backend.\n"
            );
        }

        goto cleanup;
    }

    if (!backend_emit_module(
            backend,
            module,
            options,
            diagnostics
        )) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[COMPILER ERROR] Native code generation failed.\n"
            );
        }

        goto cleanup;
    }

    success = true;

    if (diagnostics) {
        fprintf(
            diagnostics,
            "[COMPILER] Native output generated successfully: %s\n",
            options->output_path
        );
    }

cleanup:

    /* Release resources in dependency-safe order. */

    backend_free(backend);

    ir_builder_free(builder);
    ir_module_free(module);

    if (semantic_initialized) {
        semantic_destroy(&analyzer);
    }

    ast_program_free(program);

    return success;
}

bool compiler_compile_source(
    const char* source,
    const BackendOptions* options,
    FILE* diagnostics
) {
    const char* sources[] = {
        source
    };

    return compiler_compile_sources(
        sources,
        1,
        options,
        diagnostics
    );
}