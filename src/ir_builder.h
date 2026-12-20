#ifndef MIXALL_IR_BUILDER_H
#define MIXALL_IR_BUILDER_H

#include "ast.h"
#include "ir.h"
#include "semantic_model.h"

#include <stddef.h>
#include <stdbool.h>

/* =====================================================
   IR Builder
   ===================================================== */

typedef struct IRBuilder IRBuilder;
typedef struct IRBuilderLocal IRBuilderLocal;

struct IRBuilderLocal {
    const SemanticSymbol* symbol;
    IRValue* address;
    IRBuilderLocal* next;
};

struct IRBuilder {
    IRModule* module;

    const SemanticModel* semantic_model;
    const AstProgram* program;

    IRFunction* current_function;
    IRBasicBlock* current_block;
    IRBuilderLocal* locals;

    IRBasicBlock* current_loop_continue;
    IRBasicBlock* current_loop_break;

    size_t error_count;
    bool aggregate_types_built;
    bool function_signatures_built;
    bool function_entries_built;
    bool function_bodies_built;
};

/* =====================================================
   Lifecycle
   ===================================================== */

IRBuilder* ir_builder_new(
    IRModule* module,
    const SemanticModel* semantic_model,
    const AstProgram* program
);

void ir_builder_free(
    IRBuilder* builder
);

/* =====================================================
   Type conversion
   ===================================================== */

IRType* ir_builder_get_type(
    IRBuilder* builder,
    const SemanticType* semantic_type
);

bool ir_builder_build_aggregate_types(
    IRBuilder* builder
);

bool ir_builder_build_function_signatures(
    IRBuilder* builder
);

bool ir_builder_build_function_entries(
    IRBuilder* builder
);

bool ir_builder_build_function_bodies(
    IRBuilder* builder
);

#endif
