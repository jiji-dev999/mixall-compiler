
#include "semantic_model.h"

#include <stdlib.h>
#include <string.h>

/* =====================================================
   Internal helpers
   ===================================================== */

static bool names_equal(
    const char* left,
    const char* right
) {
    if (!left || !right) {
        return false;
    }

    return strcmp(left, right) == 0;
}

/* =====================================================
   Symbol cleanup
   ===================================================== */

static void semantic_symbols_free(
    SemanticSymbol* symbol
) {
    while (symbol) {
        SemanticSymbol* next = symbol->next;

        free(symbol);
        symbol = next;
    }
}

/* =====================================================
   Scope cleanup
   ===================================================== */

static void semantic_scope_free(
    SemanticScope* scope
) {
    while (scope) {
        SemanticScope* next = scope->next_sibling;

        semantic_scope_free(scope->first_child);

        semantic_symbols_free(scope->symbols);

        free(scope);
        scope = next;
    }
}

/* =====================================================
   Parameter cleanup
   ===================================================== */

static void semantic_parameters_free(
    SemanticParameter* parameter
) {
    while (parameter) {
        SemanticParameter* next = parameter->next;

        free(parameter);
        parameter = next;
    }
}

/* =====================================================
   Function cleanup
   ===================================================== */

static void semantic_functions_free(
    SemanticFunction* function
) {
    while (function) {
        SemanticFunction* next = function->next;

        semantic_parameters_free(
            function->parameters
        );

        /*
         * root_scope is owned by the scope tree.
         * It must not be freed here.
         */

        free(function);
        function = next;
    }
}

/* =====================================================
   Type cleanup
   ===================================================== */

static void semantic_types_free(
    SemanticType* type
) {
    while (type) {
        SemanticType* next = type->next;

        free(type->generic_args);

        free(type);
        type = next;
    }
}

/* =====================================================
   Struct cleanup
   ===================================================== */

static void semantic_fields_free(
    SemanticField* field
) {
    while (field) {
        SemanticField* next = field->next;

        free(field);
        field = next;
    }
}

static void semantic_structs_free(
    SemanticStruct* structure
) {
    while (structure) {
        SemanticStruct* next = structure->next;

        semantic_fields_free(structure->fields);

        free(structure);
        structure = next;
    }
}

/* =====================================================
   Enum cleanup
   ===================================================== */

static void semantic_variants_free(
    SemanticEnumVariant* variant
) {
    while (variant) {
        SemanticEnumVariant* next = variant->next;

        free(variant->payload_types);

        free(variant);
        variant = next;
    }
}

static void semantic_enums_free(
    SemanticEnum* enumeration
) {
    while (enumeration) {
        SemanticEnum* next = enumeration->next;

        semantic_variants_free(
            enumeration->variants
        );

        free(enumeration);
        enumeration = next;
    }
}

/* =====================================================
   Expression information cleanup
   ===================================================== */

static void semantic_expressions_free(
    SemanticExpressionInfo* expression
) {
    while (expression) {

        SemanticExpressionInfo* next =
            expression->next;

        SemanticInitializerField* field =
            expression->initializer_fields;

        while (field) {

            SemanticInitializerField* field_next =
                field->next;

            free(field);

            field = field_next;
        }

        SemanticArrayElement* array_element =
            expression->array_elements;

        while (array_element) {

            SemanticArrayElement* element_next =
                array_element->next;

            free(array_element);

            array_element = element_next;
        }

        free(expression);

        expression = next;
    }
}

/* =====================================================
   AST type information cleanup
   ===================================================== */

static void semantic_type_infos_free(
    SemanticTypeInfo* info
) {
    while (info) {
        SemanticTypeInfo* next = info->next;

        free(info);
        info = next;
    }
}

/* =====================================================
   Model lifecycle
   ===================================================== */

SemanticModel* semantic_model_new(
    const AstProgram* program
) {
    SemanticModel* model = calloc(
        1,
        sizeof(SemanticModel)
    );

    if (!model) {
        return NULL;
    }

    model->program = program;

    model->global_scope = calloc(
        1,
        sizeof(SemanticScope)
    );

    if (!model->global_scope) {
        free(model);
        return NULL;
    }

    return model;
}

void semantic_model_free(
    SemanticModel* model
) {
    if (!model) {
        return;
    }

    /*
     * The AST owns all source declarations and strings.
     * The semantic model only owns its internal records.
     */

    semantic_expressions_free(
        model->expressions
    );

    semantic_type_infos_free(
        model->type_infos
    );

    semantic_functions_free(
        model->functions
    );

    semantic_structs_free(
        model->structures
    );

    semantic_enums_free(
        model->enumerations
    );

    semantic_types_free(
        model->types
    );

    /*
     * The global scope owns the complete scope tree,
     * including function root scopes.
     */

    semantic_scope_free(
        model->global_scope
    );

    free(model);
}

/* =====================================================
   Type queries
   ===================================================== */

SemanticType* semantic_model_find_type(
    const SemanticModel* model,
    const char* name
) {
    if (!model || !name) {
        return NULL;
    }

    for (
        SemanticType* type = model->types;
        type;
        type = type->next
    ) {
        if (names_equal(type->name, name)) {
            return type;
        }
    }

    return NULL;
}

/* =====================================================
   Expression queries
   ===================================================== */

const SemanticExpressionInfo*
semantic_model_get_expression_info(
    const SemanticModel* model,
    const AstExpr* expression
) {
    if (!model || !expression) {
        return NULL;
    }

    for (
        SemanticExpressionInfo* info =
            model->expressions;
        info;
        info = info->next
    ) {
        if (info->expression == expression) {
            return info;
        }
    }

    return NULL;
}

SemanticType* semantic_model_get_expression_type(
    const SemanticModel* model,
    const AstExpr* expression
) {
    const SemanticExpressionInfo* info =
        semantic_model_get_expression_info(
            model,
            expression
        );

    return info ? info->type : NULL;
}

/* =====================================================
   Symbol resolution
   ===================================================== */

SemanticSymbol* semantic_model_resolve_identifier(
    const SemanticModel* model,
    const AstExpr* identifier
) {
    if (!model ||
        !identifier ||
        identifier->kind != AST_EXPR_IDENTIFIER) {
        return NULL;
    }

    const SemanticExpressionInfo* info =
        semantic_model_get_expression_info(
            model,
            identifier
        );

    if (!info) {
        return NULL;
    }

    return info->resolved_symbol;
}

SemanticSymbol* semantic_model_lookup_symbol(
    const SemanticScope* scope,
    const char* name
) {
    if (!scope || !name) {
        return NULL;
    }

    for (
        const SemanticScope* current = scope;
        current;
        current = current->parent
    ) {
        for (
            SemanticSymbol* symbol = current->symbols;
            symbol;
            symbol = symbol->next
        ) {
            if (names_equal(symbol->name, name)) {
                return symbol;
            }
        }
    }

    return NULL;
}

/* =====================================================
   Function queries
   ===================================================== */

SemanticFunction* semantic_model_find_function(
    const SemanticModel* model,
    const char* name
) {
    if (!model || !name) {
        return NULL;
    }

    for (
        SemanticFunction* function =
            model->functions;
        function;
        function = function->next
    ) {
        if (names_equal(function->name, name)) {
            return function;
        }
    }

    return NULL;
}

SemanticFunction* semantic_model_resolve_call(
    const SemanticModel* model,
    const AstExpr* call
) {
    if (!model ||
        !call ||
        call->kind != AST_EXPR_CALL) {
        return NULL;
    }

    /*
     * Prefer the exact function resolved during
     * semantic analysis.
     */

    const SemanticExpressionInfo* info =
        semantic_model_get_expression_info(
            model,
            call
        );

    if (info && info->resolved_function) {
        return info->resolved_function;
    }

    /*
     * Fallback for direct identifier calls.
     */

    const AstExpr* callee = call->call.callee;

    if (!callee ||
        callee->kind != AST_EXPR_IDENTIFIER) {
        return NULL;
    }

    return semantic_model_find_function(
        model,
        callee->identifier
    );
}

/* =====================================================
   Aggregate queries
   ===================================================== */

SemanticStruct* semantic_model_find_struct(
    const SemanticModel* model,
    const char* name
) {
    if (!model || !name) {
        return NULL;
    }

    for (
        SemanticStruct* structure =
            model->structures;
        structure;
        structure = structure->next
    ) {
        if (names_equal(structure->name, name)) {
            return structure;
        }
    }

    return NULL;
}

SemanticEnum* semantic_model_find_enum(
    const SemanticModel* model,
    const char* name
) {
    if (!model || !name) {
        return NULL;
    }

    for (
        SemanticEnum* enumeration =
            model->enumerations;
        enumeration;
        enumeration = enumeration->next
    ) {
        if (names_equal(enumeration->name, name)) {
            return enumeration;
        }
    }

    return NULL;
}

/* =====================================================
   Scope lookup
   ===================================================== */

static SemanticScope* find_scope_recursive(
    SemanticScope* scope,
    const AstStmt* statement
) {
    for (
        SemanticScope* current = scope;
        current;
        current = current->next_sibling
    ) {
        if (current->owner_statement == statement) {
            return current;
        }

        SemanticScope* found =
            find_scope_recursive(
                current->first_child,
                statement
            );

        if (found) {
            return found;
        }
    }

    return NULL;
}

static SemanticScope* find_match_arm_scope_recursive(
    SemanticScope* scope,
    const AstMatchArm* arm
) {
    for (
        SemanticScope* current = scope;
        current;
        current = current->next_sibling
    ) {
        if (current->owner_match_arm == arm) {
            return current;
        }

        SemanticScope* found =
            find_match_arm_scope_recursive(
                current->first_child,
                arm
            );

        if (found) {
            return found;
        }
    }

    return NULL;
}

SemanticScope* semantic_model_get_scope(
    const SemanticModel* model,
    const AstStmt* statement
) {
    if (!model || !statement) {
        return NULL;
    }

    return find_scope_recursive(
        model->global_scope,
        statement
    );
}

SemanticScope* semantic_model_get_match_arm_scope(
    const SemanticModel* model,
    const AstMatchArm* arm
) {
    if (!model || !arm) {
        return NULL;
    }

    return find_match_arm_scope_recursive(
        model->global_scope,
        arm
    );
}