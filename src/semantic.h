
#ifndef MIXALL_SEMANTIC_H
#define MIXALL_SEMANTIC_H

#include "ast.h"
#include "semantic_model.h"

#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    const AstProgram* program;
    FILE* output;
    size_t error_count;

    SemanticModel* model;
} SemanticAnalyzer;

void semantic_init(
    SemanticAnalyzer* analyzer,
    const AstProgram* program,
    FILE* output
);

void semantic_destroy(
    SemanticAnalyzer* analyzer
);

bool semantic_analyze(SemanticAnalyzer* analyzer);

size_t semantic_error_count(
    const SemanticAnalyzer* analyzer
);

#endif
