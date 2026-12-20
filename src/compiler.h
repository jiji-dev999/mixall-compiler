#ifndef MIXALL_COMPILER_H
#define MIXALL_COMPILER_H

#include "backend.h"

#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>

/*
 * Compile Mixall source code into native output.
 *
 * The output format and target are controlled
 * through BackendOptions.
 */
bool compiler_compile_source(
    const char* source,
    const BackendOptions* options,
    FILE* diagnostics
);

/*
 * Compile multiple Mixall source files as one program.
 * Each source is parsed independently, then all units
 * are analyzed and compiled together.
 */
bool compiler_compile_sources(
    const char* const* sources,
    size_t source_count,
    const BackendOptions* options,
    FILE* diagnostics
);

#endif
