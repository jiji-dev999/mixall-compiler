
#include "semantic.h"

#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>

/* =====================================================
   Internal data structures
   ===================================================== */

typedef struct SemanticLocalSymbol {
    const char* name;
    const char* type_name;
    const AstType* declared_type;
    AstType* inferred_type;
    bool is_mutable;
    struct SemanticLocalSymbol* next;
} SemanticLocalSymbol;

typedef struct SemanticLocalScope {
    SemanticLocalSymbol* symbols;
    struct SemanticLocalScope* parent;
} SemanticLocalScope;

typedef struct SemanticLocalFunction {
    const AstFunction* function;
    struct SemanticLocalFunction* next;
} SemanticLocalFunction;

typedef struct {
    SemanticAnalyzer* analyzer;
    SemanticLocalScope* scope;
    SemanticScope* model_scope;
    SemanticLocalFunction* functions;
    const char* expected_return_type;
    const AstType* expected_return_ast_type;
    bool inside_function;
    int loop_depth;
} SemanticContext;

static SemanticExpressionInfo* semantic_model_record_expression(
    SemanticContext* context,
    const AstExpr* expression,
    const char* expected_type
);

#define TYPE_INT_LITERAL   "<integer-literal>"
#define TYPE_FLOAT_LITERAL "<float-literal>"
#define TYPE_BOOL          "bool"
#define TYPE_POINTER       "<pointer>"

/* =====================================================
   Diagnostics
   ===================================================== */

static void semantic_error(
    SemanticAnalyzer* analyzer,
    AstLocation location,
    const char* message,
    const char* name
) {
    if (analyzer->output) {
        fprintf(
            analyzer->output,
            "[Semantic Error] line %d, column %d: ",
            location.line,
            location.column
        );

        if (name) {
            fprintf(analyzer->output, message, name);
        } else {
            fputs(message, analyzer->output);
        }

        fputc('\n', analyzer->output);
    }

    analyzer->error_count++;
}

/* =====================================================
   Type helpers
   ===================================================== */

static const char* get_type_name(const AstType* type) {
    if (!type) {
        return NULL;
    }

    if (type->kind == AST_TYPE_NAMED ||
        type->kind == AST_TYPE_GENERIC) {
        return type->name;
    }

    if (type->kind == AST_TYPE_POINTER) {
        return TYPE_POINTER;
    }

    return NULL;
}

static bool is_integer_type(const char* name) {
    if (!name) return false;

    return strcmp(name, "i8") == 0 ||
           strcmp(name, "i16") == 0 ||
           strcmp(name, "i32") == 0 ||
           strcmp(name, "i64") == 0 ||
           strcmp(name, "u8") == 0 ||
           strcmp(name, "u16") == 0 ||
           strcmp(name, "u32") == 0 ||
           strcmp(name, "u64") == 0;
}

static bool is_float_type(const char* name) {
    if (!name) return false;

    return strcmp(name, "f32") == 0 ||
           strcmp(name, "f64") == 0;
}

static bool is_c_abi_type(
    const AstType* type,
    bool allow_void
) {
    if (!type) {
        return false;
    }

    switch (type->kind) {

        case AST_TYPE_NAMED:
            if (!type->name) {
                return false;
            }

            if (allow_void &&
                strcmp(type->name, "void") == 0) {
                return true;
            }

            return is_integer_type(type->name) ||
                   is_float_type(type->name) ||
                   strcmp(type->name, "string") == 0;


        case AST_TYPE_POINTER:
            return type->element_type &&
                   is_c_abi_type(
                       type->element_type,
                       true
                   );

        default:
            return false;
    }
}

static bool is_numeric_type(const char* name) {
    return is_integer_type(name) || is_float_type(name);
}

static bool types_compatible(
    const char* expected,
    const char* actual
) {
    if (!expected || !actual) {
        return true;
    }

    if (strcmp(expected, actual) == 0) {
        return true;
    }

    if (strcmp(actual, TYPE_INT_LITERAL) == 0) {
        return is_integer_type(expected) ||
               is_float_type(expected);
    }

    if (strcmp(actual, TYPE_FLOAT_LITERAL) == 0) {
        return is_float_type(expected);
    }

    if (strcmp(expected, TYPE_POINTER) == 0 ||
        strcmp(actual, TYPE_POINTER) == 0) {
        return strcmp(expected, actual) == 0;
    }

    return false;
}

/*
 * Compare semantic types structurally.
 *
 * Pointer compatibility requires matching pointee types,
 * including nested pointer levels.
 */
static bool semantic_types_match(
    const SemanticType* left,
    const SemanticType* right
) {
    if (!left || !right) {
        return false;
    }

    if (left == right) {
        return true;
    }

    if (left->kind != right->kind) {
        return false;
    }

    switch (left->kind) {

        case SEMANTIC_TYPE_POINTER:
            return semantic_types_match(
                left->element_type,
                right->element_type
            );

        case SEMANTIC_TYPE_ARRAY:
            return left->array_size == right->array_size &&
                   semantic_types_match(
                       left->element_type,
                       right->element_type
                   );

        case SEMANTIC_TYPE_INTEGER:
            return left->bit_width == right->bit_width &&
                   left->is_signed == right->is_signed;

        case SEMANTIC_TYPE_FLOAT:
            return left->bit_width == right->bit_width;

        case SEMANTIC_TYPE_STRUCT:
            return left->structure_declaration ==
                   right->structure_declaration;

        case SEMANTIC_TYPE_ENUM:
            return left->enum_declaration ==
                   right->enum_declaration;

        default:
            if (left->name && right->name) {
                return strcmp(left->name, right->name) == 0;
            }

            return true;
    }
}

/* =====================================================
   Scope management
   ===================================================== */

static void scope_init(
    SemanticLocalScope* scope,
    SemanticLocalScope* parent
) {
    scope->symbols = NULL;
    scope->parent = parent;
}

static void scope_destroy(SemanticLocalScope* scope) {
    SemanticLocalSymbol* symbol = scope->symbols;

    while (symbol) {
        SemanticLocalSymbol* next = symbol->next;

        ast_type_free(symbol->inferred_type);

        free(symbol);
        symbol = next;
    }

    scope->symbols = NULL;
}

static SemanticLocalSymbol* scope_find_local(
    SemanticLocalScope* scope,
    const char* name
) {
    for (SemanticLocalSymbol* symbol = scope->symbols;
         symbol;
         symbol = symbol->next) {
        if (strcmp(symbol->name, name) == 0) {
            return symbol;
        }
    }

    return NULL;
}

static SemanticLocalSymbol* scope_find(
    SemanticLocalScope* scope,
    const char* name
) {
    for (SemanticLocalScope* current = scope;
         current;
         current = current->parent) {
        SemanticLocalSymbol* symbol =
            scope_find_local(current, name);

        if (symbol) {
            return symbol;
        }
    }

    return NULL;
}

static bool scope_define(
    SemanticLocalScope* scope,
    const char* name,
    const char* type_name,
    const AstType* declared_type,
    bool is_mutable
) {
    if (!name || scope_find_local(scope, name)) {
        return false;
    }

    SemanticLocalSymbol* symbol =
        malloc(sizeof(SemanticLocalSymbol));

    if (!symbol) {
        return false;
    }

    symbol->name = name;
    symbol->type_name = type_name;
    symbol->declared_type = declared_type;
    symbol->inferred_type = NULL;
    symbol->is_mutable = is_mutable;
    symbol->next = scope->symbols;
    scope->symbols = symbol;

    return true;
}

/* =====================================================
   Function table
   ===================================================== */

static const AstFunction* find_function(
    SemanticLocalFunction* functions,
    const char* name
) {
    for (SemanticLocalFunction* item = functions;
         item;
         item = item->next) {
        if (item->function->name &&
            strcmp(item->function->name, name) == 0) {
            return item->function;
        }
    }

    return NULL;
}

static bool register_function(
    SemanticContext* context,
    const AstFunction* function
) {
    if (!function->name) {
        return true;
    }

    if (find_function(context->functions, function->name)) {
        semantic_error(
            context->analyzer,
            function->location,
            "Duplicate function '%s'.",
            function->name
        );
        return false;
    }

    SemanticLocalFunction* item =
        malloc(sizeof(SemanticLocalFunction));

    if (!item) {
        return false;
    }

    item->function = function;
    item->next = context->functions;
    context->functions = item;

    return true;
}

static void free_functions(SemanticLocalFunction* functions) {
    while (functions) {
        SemanticLocalFunction* next = functions->next;
        free(functions);
        functions = next;
    }
}

/* =====================================================
   Struct table helpers
   ===================================================== */

static const AstStruct* find_struct(
    const SemanticContext* context,
    const char* name
) {
    if (!name)
        return NULL;

    for (const AstUnit* unit = context->analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind == AST_DECL_STRUCT &&
                declaration->structure.name &&
                strcmp(declaration->structure.name, name) == 0) {
                return &declaration->structure;
            }
        }
    }

    return NULL;
}

static const AstField* find_struct_field(
    const AstStruct* structure,
    const char* field_name
) {
    if (!structure || !field_name)
        return NULL;

    for (const AstField* field = structure->fields;
         field;
         field = field->next) {
        if (field->name &&
            strcmp(field->name, field_name) == 0) {
            return field;
        }
    }

    return NULL;
}

static void validate_structs(SemanticContext* context) {
    for (const AstUnit* unit = context->analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind != AST_DECL_STRUCT ||
                declaration->structure.generic_params != NULL)
                continue;

            const AstStruct* structure =
                &declaration->structure;

            if (structure->name &&
                find_struct(context, structure->name) != structure) {
                semantic_error(
                    context->analyzer,
                    structure->location,
                    "Duplicate struct type name.",
                    NULL
                );
            }

            for (const AstField* field = structure->fields;
                 field;
                 field = field->next) {
                for (const AstField* other = field->next;
                     other;
                     other = other->next) {
                    if (field->name && other->name &&
                        strcmp(field->name, other->name) == 0) {
                        semantic_error(
                            context->analyzer,
                            structure->location,
                            "Duplicate field in struct.",
                            NULL
                        );
                        break;
                    }
                }
            }
        }
    }
}

static const AstEnum* find_enum(
    const SemanticContext* context,
    const char* name
) {
    if (!name)
        return NULL;

    for (const AstUnit* unit = context->analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind == AST_DECL_ENUM &&
                declaration->enumeration.name &&
                strcmp(declaration->enumeration.name, name) == 0) {
                return &declaration->enumeration;
            }
        }
    }

    return NULL;
}

static bool enum_has_variant(
    const AstEnum* enumeration,
    const char* variant_name
) {
    if (!enumeration || !variant_name)
        return false;

    for (const AstEnumVariant* variant = enumeration->variants;
         variant;
         variant = variant->next) {
        if (variant->name &&
            strcmp(variant->name, variant_name) == 0) {
            return true;
        }
    }

    return false;
}

static void validate_enums(SemanticContext* context) {
    for (const AstUnit* unit = context->analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind != AST_DECL_ENUM)
                continue;

            const AstEnum* enumeration =
                &declaration->enumeration;

            if (enumeration->name &&
                find_enum(context, enumeration->name) != enumeration) {
                semantic_error(
                    context->analyzer,
                    enumeration->location,
                    "Duplicate enum type name.",
                    NULL
                );
            }

            for (const AstEnumVariant* variant =
                     enumeration->variants;
                 variant;
                 variant = variant->next) {
                for (const AstEnumVariant* other = variant->next;
                     other;
                     other = other->next) {
                    if (variant->name && other->name &&
                        strcmp(variant->name, other->name) == 0) {
                        semantic_error(
                            context->analyzer,
                            enumeration->location,
                            "Duplicate variant in enum.",
                            NULL
                        );
                        break;
                    }
                }
            }
        }
    }
}

static bool is_builtin_type_name(const char* name) {
    if (!name)
        return false;

    return is_numeric_type(name) ||
           strcmp(name, "bool") == 0 ||
           strcmp(name, "char") == 0 ||
           strcmp(name, "string") == 0 ||
           strcmp(name, "any") == 0;
}

static bool is_valid_declared_type(
    const SemanticContext* context,
    const AstType* type
) {
    if (!type)
        return false;

    switch (type->kind) {
        case AST_TYPE_NAMED:
        case AST_TYPE_GENERIC:
            if (!type->name)
                return false;

            return is_builtin_type_name(type->name) ||
                   find_struct(context, type->name) != NULL ||
                   find_enum(context, type->name) != NULL;

        case AST_TYPE_ARRAY:
            return type->array_size > 0 &&
                   type->element_type &&
                   is_valid_declared_type(
                       context,
                       type->element_type
                   );

        case AST_TYPE_POINTER:
            return type->element_type &&
                   (
                       (
                           type->element_type->kind ==
                               AST_TYPE_NAMED &&
                           type->element_type->name &&
                           strcmp(
                               type->element_type->name,
                               "void"
                           ) == 0
                       ) ||
                       is_valid_declared_type(
                           context,
                           type->element_type
                       )
                   );

        default:
            return false;
    }
}

static void validate_declared_types(
    SemanticContext* context
) {
    for (const AstUnit* unit =
             context->analyzer->program->units;
         unit;
         unit = unit->next) {

        for (const AstDecl* declaration =
                 unit->declarations;
             declaration;
             declaration = declaration->next) {

            if (declaration->kind == AST_DECL_STRUCT) {
                if (declaration->structure.generic_params != NULL) 
                    continue;

                const AstStruct* structure =
                    &declaration->structure;

                for (const AstField* field =
                         structure->fields;
                     field;
                     field = field->next) {

                    if (!is_valid_declared_type(
                            context,
                            field->type
                        )) {
                        semantic_error(
                            context->analyzer,
                            structure->location,
                            "Unknown or invalid field type.",
                            NULL
                        );
                    }
                }
            }

            if (declaration->kind == AST_DECL_FUNCTION) {
                if (declaration->function.generic_params != NULL) 
                    continue;

                const AstFunction* function =
                    &declaration->function;

                for (const AstParameter* parameter =
                         function->parameters;
                     parameter;
                     parameter = parameter->next) {

                    if (!is_valid_declared_type(
                            context,
                            parameter->type
                        )) {
                        semantic_error(
                            context->analyzer,
                            function->location,
                            "Unknown or invalid parameter type.",
                            NULL
                        );
                    }
                }

                if (function->return_type) {

                    bool valid_return_type =
                        is_valid_declared_type(
                            context,
                            function->return_type
                        );

                    if (function->is_external &&
                        function->return_type->kind ==
                            AST_TYPE_NAMED &&
                        function->return_type->name &&
                        strcmp(
                            function->return_type->name,
                            "void"
                        ) == 0) {

                        valid_return_type = true;
                    }

                    if (!valid_return_type) {
                        semantic_error(
                            context->analyzer,
                            function->location,
                            "Unknown or invalid return type.",
                            NULL
                        );
                    }
                }
            }
        }
    }
}

/* =====================================================
   Expression analysis
   ===================================================== */

static bool analyze_array_initializer(
    SemanticContext* context,
    const AstType* expected_type,
    const AstExpr* initializer
);

static const char* analyze_expression(
    SemanticContext* context,
    const AstExpr* expression
);

static char* semantic_string_copy(const char* value) {
    if (!value)
        return NULL;

    size_t length = strlen(value) + 1;
    char* copy = malloc(length);

    if (!copy)
        return NULL;

    memcpy(copy, value, length);
    return copy;
}

static AstType* semantic_type_new_named(const char* name) {
    if (!name)
        return NULL;

    AstType* type = calloc(1, sizeof(AstType));

    if (!type)
        return NULL;

    type->kind = AST_TYPE_NAMED;
    type->name = semantic_string_copy(name);

    if (!type->name) {
        free(type);
        return NULL;
    }

    return type;
}

static AstType* semantic_type_clone(const AstType* source) {
    if (!source)
        return NULL;

    AstType* copy = calloc(1, sizeof(AstType));

    if (!copy)
        return NULL;

    copy->kind = source->kind;
    copy->location = source->location;
    copy->array_size = source->array_size;
    copy->generic_count = source->generic_count;

    if (source->name) {
        copy->name = semantic_string_copy(source->name);

        if (!copy->name)
            goto clone_error;
    }

    if (source->element_type) {
        copy->element_type =
            semantic_type_clone(source->element_type);

        if (!copy->element_type)
            goto clone_error;
    }

    if (source->generic_count > 0) {
        copy->generic_args = calloc(
            source->generic_count,
            sizeof(AstType*)
        );

        if (!copy->generic_args)
            goto clone_error;

        for (size_t i = 0; i < source->generic_count; i++) {
            copy->generic_args[i] =
                semantic_type_clone(source->generic_args[i]);

            if (!copy->generic_args[i])
                goto clone_error;
        }
    }

    if (source->next) {
        copy->next = semantic_type_clone(source->next);

        if (!copy->next)
            goto clone_error;
    }

    return copy;

clone_error:
    ast_type_free(copy);
    return NULL;
}

static bool semantic_types_equal(
    const AstType* left,
    const AstType* right
) {
    if (!left || !right)
        return left == right;

    if (left->kind != right->kind)
        return false;

    if (left->kind == AST_TYPE_NAMED ||
        left->kind == AST_TYPE_GENERIC) {

        if (!left->name || !right->name ||
            strcmp(left->name, right->name) != 0) {
            return false;
        }
    }

    if (left->kind == AST_TYPE_ARRAY &&
        left->array_size != right->array_size) {
        return false;
    }

    if (!semantic_types_equal(
            left->element_type,
            right->element_type
        )) {
        return false;
    }

    if (left->generic_count != right->generic_count)
        return false;

    for (size_t i = 0; i < left->generic_count; i++) {
        if (!semantic_types_equal(
                left->generic_args[i],
                right->generic_args[i]
            )) {
            return false;
        }
    }

    return semantic_types_equal(left->next, right->next);
}

static AstType* infer_expression_type(
    SemanticContext* context,
    const AstExpr* expression
) {
    if (!expression)
        return NULL;

    switch (expression->kind) {
        case AST_EXPR_INTEGER: {
            if (expression->integer_value < INT32_MIN ||
                expression->integer_value > INT32_MAX) {
                return NULL;
            }

            return semantic_type_new_named("i32");
        }

        case AST_EXPR_FLOAT:
            return semantic_type_new_named("f64");

        case AST_EXPR_STRING:
            return semantic_type_new_named("string");

        case AST_EXPR_CHAR:
            return semantic_type_new_named("char");

        case AST_EXPR_BOOLEAN:
            return semantic_type_new_named("bool");

        case AST_EXPR_CAST:
            return semantic_type_clone(expression->cast.target_type);

        case AST_EXPR_IDENTIFIER: {
            SemanticLocalSymbol* symbol = scope_find(
                context->scope,
                expression->identifier
            );

            if (!symbol)
                return NULL;

            if (symbol->declared_type)
                return semantic_type_clone(symbol->declared_type);

            if (symbol->inferred_type)
                return semantic_type_clone(symbol->inferred_type);

            if (symbol->type_name) {
                if (strcmp(symbol->type_name, TYPE_INT_LITERAL) == 0)
                    return semantic_type_new_named("i32");

                if (strcmp(symbol->type_name, TYPE_FLOAT_LITERAL) == 0)
                    return semantic_type_new_named("f64");

                return semantic_type_new_named(symbol->type_name);
            }

            return NULL;
        }

        case AST_EXPR_BINARY: {
            AstType* left_type = infer_expression_type(
                context,
                expression->binary.left
            );

            AstType* right_type = infer_expression_type(
                context,
                expression->binary.right
            );

            if (!left_type || !right_type) {
                ast_type_free(left_type);
                ast_type_free(right_type);
                return NULL;
            }

            const char* left_name = get_type_name(left_type);
            const char* right_name = get_type_name(right_type);

            AstOperator op = expression->binary.op;

            bool left_integer =
                is_integer_type(left_name);

            bool right_integer =
                is_integer_type(right_name);

            bool left_float =
                is_float_type(left_name);

            bool right_float =
                is_float_type(right_name);

            bool left_numeric =
                left_integer || left_float;

            bool right_numeric =
                right_integer || right_float;

            bool left_literal =
                expression->binary.left->kind == AST_EXPR_INTEGER ||
                (
                    expression->binary.left->kind == AST_EXPR_UNARY &&
                    expression->binary.left->unary.op == AST_OP_NEGATE &&
                    expression->binary.left->unary.operand &&
                    expression->binary.left->unary.operand->kind ==
                        AST_EXPR_INTEGER
                );

            bool right_literal =
                expression->binary.right->kind == AST_EXPR_INTEGER ||
                (
                    expression->binary.right->kind == AST_EXPR_UNARY &&
                    expression->binary.right->unary.op == AST_OP_NEGATE &&
                    expression->binary.right->unary.operand &&
                    expression->binary.right->unary.operand->kind ==
                        AST_EXPR_INTEGER
                );

            bool compatible =
                semantic_types_equal(left_type, right_type) ||
                (left_literal && right_float) ||
                (right_literal && left_float);

            AstType* result = NULL;

            switch (op) {
                case AST_OP_ADD:
                case AST_OP_SUB:
                case AST_OP_MUL:
                case AST_OP_DIV:
                case AST_OP_MOD: {
                    if ((op == AST_OP_ADD || op == AST_OP_SUB) &&
                        left_type->kind == AST_TYPE_POINTER &&
                        left_type->element_type &&
                        (right_integer || right_literal)) {
                        result = semantic_type_clone(left_type);
                        break;
                    }

                    if (left_numeric && right_numeric && compatible) {
                        if (left_float) {
                            result = semantic_type_clone(left_type);
                        } else if (right_float) {
                            result = semantic_type_clone(right_type);
                        } else {
                            result = semantic_type_clone(left_type);
                        }
                    }
                    break;
                }

                case AST_OP_LOGICAL_AND:
                case AST_OP_LOGICAL_OR:
                    if (left_name && right_name &&
                        strcmp(left_name, TYPE_BOOL) == 0 &&
                        strcmp(right_name, TYPE_BOOL) == 0) {
                        result = semantic_type_new_named("bool");
                    }
                    break;

                case AST_OP_EQUAL:
                case AST_OP_NOT_EQUAL:
                    if (compatible) {
                        result = semantic_type_new_named("bool");
                    }
                    break;

                case AST_OP_LESS:
                case AST_OP_LESS_EQUAL:
                case AST_OP_GREATER:
                case AST_OP_GREATER_EQUAL:
                    if (left_numeric && right_numeric && compatible) {
                        result = semantic_type_new_named("bool");
                    }
                    break;

                case AST_OP_BIT_AND:
                case AST_OP_BIT_OR:
                    if (left_integer && right_integer &&
                        semantic_types_equal(left_type, right_type)) {
                        result = semantic_type_clone(left_type);
                    }
                    break;

                default:
                    break;
            }

            ast_type_free(left_type);
            ast_type_free(right_type);

            return result;
        }

        case AST_EXPR_UNARY:
            if (expression->unary.op == AST_OP_NEGATE) {
                return infer_expression_type(
                    context,
                    expression->unary.operand
                );
            }

            if (expression->unary.op == AST_OP_NOT)
                return semantic_type_new_named("bool");

            if (expression->unary.op == AST_OP_DEREFERENCE) {
                AstType* ptr_type = infer_expression_type(
                    context,
                    expression->unary.operand
                );
                if (!ptr_type ||
                    ptr_type->kind != AST_TYPE_POINTER ||
                    !ptr_type->element_type) {
                    ast_type_free(ptr_type);
                    return NULL;
                }
                AstType* elem = semantic_type_clone(ptr_type->element_type);
                ast_type_free(ptr_type);
                return elem;
            }

            return NULL;

        case AST_EXPR_INDEX: {
            AstType* object_type = infer_expression_type(
                context,
                expression->index.object
            );

            if (!object_type)
                return NULL;

            if ((object_type->kind != AST_TYPE_ARRAY &&
                 object_type->kind != AST_TYPE_POINTER) ||
                !object_type->element_type) {

                ast_type_free(object_type);
                return NULL;
            }

            AstType* element_type = semantic_type_clone(
                object_type->element_type
            );

            ast_type_free(object_type);

            return element_type;
        }

        case AST_EXPR_CALL: {
            const AstExpr* callee = expression->call.callee;

            if (!callee ||
                callee->kind != AST_EXPR_IDENTIFIER) {
                return NULL;
            }

            const AstFunction* function = find_function(
                context->functions,
                callee->identifier
            );

            if (!function || !function->return_type)
                return NULL;

            return semantic_type_clone(
                function->return_type
            );
        }

        case AST_EXPR_MEMBER: {
            if (expression->member.is_variant_access)
                return NULL;

            AstType* object_type = infer_expression_type(
                context,
                expression->member.object
            );

            if (!object_type)
                return NULL;

            const char* struct_name = get_type_name(
                object_type
            );

            if (!struct_name) {
                ast_type_free(object_type);
                return NULL;
            }

            const AstStruct* structure = find_struct(
                context,
                struct_name
            );

            if (!structure) {
                ast_type_free(object_type);
                return NULL;
            }

            const AstField* field = find_struct_field(
                structure,
                expression->member.member_name
            );

            if (!field || !field->type) {
                ast_type_free(object_type);
                return NULL;
            }

            AstType* field_type = semantic_type_clone(
                field->type
            );

            ast_type_free(object_type);

            return field_type;
        }

        case AST_EXPR_STRUCT_INIT: {
            const char* type_name =
                expression->struct_init.type_name;

            if (!type_name)
                return NULL;

            const AstStruct* structure = find_struct(
                context,
                type_name
            );

            if (!structure)
                return NULL;

            return semantic_type_new_named(
                structure->name
            );
        }

        case AST_EXPR_ARRAY: {
            size_t count = expression->array.element_count;

            if (count == 0)
                return NULL;

            AstType* element_type = infer_expression_type(
                context,
                expression->array.elements[0]
            );

            if (!element_type)
                return NULL;

            for (size_t i = 1; i < count; i++) {
                AstType* current_type = infer_expression_type(
                    context,
                    expression->array.elements[i]
                );

                if (!current_type ||
                    !semantic_types_equal(
                        element_type,
                        current_type
                    )) {

                    ast_type_free(current_type);
                    ast_type_free(element_type);
                    return NULL;
                }

                ast_type_free(current_type);
            }

            AstType* array_type = calloc(1, sizeof(AstType));

            if (!array_type) {
                ast_type_free(element_type);
                return NULL;
            }

            array_type->kind = AST_TYPE_ARRAY;
            array_type->array_size = count;
            array_type->element_type = element_type;

            return array_type;
        }

        default:
            return NULL;
    }
}

static const AstType* get_array_type_from_expression(
    SemanticContext* context,
    const AstExpr* expression
) {
    if (!expression)
        return NULL;

    if (expression->kind == AST_EXPR_IDENTIFIER) {
        SemanticLocalSymbol* symbol = scope_find(
            context->scope,
            expression->identifier
        );

        if (!symbol)
            return NULL;

        if (symbol->declared_type &&
            (symbol->declared_type->kind == AST_TYPE_ARRAY ||
             symbol->declared_type->kind == AST_TYPE_POINTER)) {
            return symbol->declared_type;
        }

        if (symbol->inferred_type &&
            (symbol->inferred_type->kind == AST_TYPE_ARRAY ||
             symbol->inferred_type->kind == AST_TYPE_POINTER)) {
            return symbol->inferred_type;
        }

        return NULL;
    }

    if (expression->kind == AST_EXPR_INDEX) {
        const AstType* parent_type =
            get_array_type_from_expression(
                context,
                expression->index.object
            );

        if (!parent_type ||
            parent_type->kind != AST_TYPE_ARRAY) {
            return NULL;
        }

        return parent_type->element_type;
    }

    if (expression->kind == AST_EXPR_MEMBER &&
        !expression->member.is_variant_access) {
        AstType* object_type = infer_expression_type(
            context,
            expression->member.object
        );
        if (!object_type) {
            return NULL;
        }
        if (object_type->kind == AST_TYPE_NAMED && object_type->name) {
            const AstStruct* structure = find_struct(
                context,
                object_type->name
            );

            if (structure) {
                for (AstField* field = structure->fields;
                     field;
                     field = field->next) {
                    if (field->name &&
                        expression->member.member_name &&
                        strcmp(field->name, expression->member.member_name) == 0) {
                        ast_type_free(object_type);
                        return field->type;
                    }
                }
            }
        }
        ast_type_free(object_type);
    }

    return NULL;
}

static bool get_integer_literal_value(
    const AstExpr* expression,
    long long* value
) {
    if (!expression || !value)
        return false;

    if (expression->kind == AST_EXPR_INTEGER) {
        *value = expression->integer_value;
        return true;
    }

    if (expression->kind == AST_EXPR_UNARY &&
        expression->unary.op == AST_OP_NEGATE) {

        if (!get_integer_literal_value(
                expression->unary.operand,
                value
            )) {
            return false;
        }

        if (*value == LLONG_MIN)
            return false;

        *value = -*value;
        return true;
    }

    return false;
}

static bool is_assignable_expression(
    const AstExpr* expression
) {
    if (!expression)
        return false;

    switch (expression->kind) {
        case AST_EXPR_IDENTIFIER:
            return true;

        case AST_EXPR_MEMBER:
            return !expression->member.is_variant_access &&
                   is_assignable_expression(
                       expression->member.object
                   );

        case AST_EXPR_INDEX:
            return is_assignable_expression(
                expression->index.object
            );

        case AST_EXPR_UNARY:
            return expression->unary.op ==
                   AST_OP_DEREFERENCE;

        default:
            return false;
    }
}

static const char* get_assignment_root_name(
    const AstExpr* expression
) {
    if (!expression)
        return NULL;

    switch (expression->kind) {
        case AST_EXPR_IDENTIFIER:
            return expression->identifier;

        case AST_EXPR_MEMBER:
            if (expression->member.is_variant_access)
                return NULL;

            return get_assignment_root_name(
                expression->member.object
            );

        case AST_EXPR_INDEX:
            return get_assignment_root_name(
                expression->index.object
            );

        default:
            return NULL;
    }
}

static SemanticType* semantic_model_resolve_ast_type(
    SemanticModel* model,
    const AstType* source_type
);

static const char* analyze_call(
    SemanticContext* context,
    const AstExpr* expression
) {
    const AstExpr* callee = expression->call.callee;

    if (!callee || callee->kind != AST_EXPR_IDENTIFIER) {
        analyze_expression(context, callee);

        for (size_t i = 0;
             i < expression->call.argument_count;
             i++) {
            analyze_expression(
                context,
                expression->call.arguments[i]
            );
        }

        return NULL;
    }

    const char* name = callee->identifier;

    const AstFunction* function =
        find_function(context->functions, name);

    if (!function) {
        semantic_error(
            context->analyzer,
            expression->location,
            "Undefined function '%s'.",
            name
        );

        for (size_t i = 0;
             i < expression->call.argument_count;
             i++) {
            analyze_expression(
                context,
                expression->call.arguments[i]
            );
        }

        return NULL;
    }

    size_t parameter_count = 0;

    for (const AstParameter* p = function->parameters;
         p;
         p = p->next) {
        parameter_count++;
    }

    if (parameter_count != expression->call.argument_count) {
        semantic_error(
            context->analyzer,
            expression->location,
            "Incorrect argument count in call to '%s'.",
            name
        );
    }

    const AstParameter* parameter = function->parameters;

    for (size_t i = 0;
         i < expression->call.argument_count;
         i++) {
        const char* actual = analyze_expression(
            context,
            expression->call.arguments[i]
        );

        if (parameter) {
            const char* expected =
                get_type_name(parameter->type);

            if (!types_compatible(expected, actual)) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Argument type mismatch in call to '%s'.",
                    name
                );
            }

            const SemanticExpressionInfo* actual_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    expression->call.arguments[i]
                );

            SemanticType* expected_semantic_type =
                semantic_model_resolve_ast_type(
                    context->analyzer->model,
                    parameter->type
                );

            if (expected_semantic_type &&
                actual_info &&
                actual_info->type) {

                bool expected_is_array =
                    expected_semantic_type->kind ==
                    SEMANTIC_TYPE_ARRAY;

                bool actual_is_array =
                    actual_info->type->kind ==
                    SEMANTIC_TYPE_ARRAY;

                if (expected_is_array || actual_is_array) {
                    if (!expected_is_array ||
                        !actual_is_array ||
                        !semantic_types_match(
                            expected_semantic_type,
                            actual_info->type
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Function argument array type mismatch.",
                            NULL
                        );
                    }
                }
            

                bool expected_is_pointer =
                    expected_semantic_type->kind ==
                    SEMANTIC_TYPE_POINTER;

                bool actual_is_pointer =
                    actual_info->type->kind ==
                    SEMANTIC_TYPE_POINTER;

                if (expected_is_pointer || actual_is_pointer) {
                    if (!expected_is_pointer ||
                        !actual_is_pointer ||
                        !semantic_types_match(
                            expected_semantic_type,
                            actual_info->type
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Function argument pointer type mismatch.",
                            NULL
                        );
                    }
                }
            
            }

            /*
             * Resolve integer literals using the parameter type.
             */
            if (actual &&
                strcmp(actual, TYPE_INT_LITERAL) == 0 &&
                is_integer_type(expected)) {

                const AstExpr* argument =
                    expression->call.arguments[i];

                /*
                 * Propagate the expected type to the operand
                 * of unary negation before resolving the outer
                 * expression.
                 */
                if (argument->kind == AST_EXPR_UNARY &&
                    argument->unary.op == AST_OP_NEGATE) {

                    if (!semantic_model_record_expression(
                            context,
                            argument->unary.operand,
                            expected
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve negated integer literal type.",
                            NULL
                        );
                    }
                }

                if (!semantic_model_record_expression(
                        context,
                        argument,
                        expected
                    )) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Failed to resolve integer literal argument type.",
                        NULL
                    );
                }
            }

            /*
             * Resolve floating-point literals using
             * the parameter type.
             */
            if (actual &&
                strcmp(actual, TYPE_FLOAT_LITERAL) == 0 &&
                is_float_type(expected)) {

                const AstExpr* argument =
                    expression->call.arguments[i];

                /*
                 * Propagate the expected type through
                 * unary negation.
                 */
                if (argument->kind == AST_EXPR_UNARY &&
                    argument->unary.op == AST_OP_NEGATE) {

                    if (!semantic_model_record_expression(
                            context,
                            argument->unary.operand,
                            expected
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve negated float literal type.",
                            NULL
                        );
                    }
                }

                if (!semantic_model_record_expression(
                        context,
                        argument,
                        expected
                    )) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Failed to resolve float literal argument type.",
                        NULL
                    );
                }
            }

            parameter = parameter->next;
        }
    }

    return get_type_name(function->return_type);
}

static const char* analyze_expression_impl(
    SemanticContext* context,
    const AstExpr* expression
) {
    if (!expression) {
        return NULL;
    }

    switch (expression->kind) {
        case AST_EXPR_INTEGER:
            return TYPE_INT_LITERAL;

        case AST_EXPR_FLOAT:
            return TYPE_FLOAT_LITERAL;

        case AST_EXPR_STRING:
            return "string";

        case AST_EXPR_CHAR:
            return "char";

        case AST_EXPR_BOOLEAN:
            return TYPE_BOOL;

        case AST_EXPR_IDENTIFIER: {
            SemanticLocalSymbol* symbol =
                scope_find(context->scope, expression->identifier);

            if (!symbol) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Undefined variable '%s'.",
                    expression->identifier
                );
                return NULL;
            }

            if (symbol->type_name)
                return symbol->type_name;

            if (symbol->declared_type)
                return get_type_name(symbol->declared_type);

            if (symbol->inferred_type)
                return get_type_name(symbol->inferred_type);

            return NULL;
        }

        case AST_EXPR_BINARY: {
            const char* left = analyze_expression(
                context,
                expression->binary.left
            );

            const char* right = analyze_expression(
                context,
                expression->binary.right
            );

            AstOperator op = expression->binary.op;

            bool left_int_literal =
                left && strcmp(left, TYPE_INT_LITERAL) == 0;

            bool right_int_literal =
                right && strcmp(right, TYPE_INT_LITERAL) == 0;

            bool left_float_literal =
                left && strcmp(left, TYPE_FLOAT_LITERAL) == 0;

            bool right_float_literal =
                right && strcmp(right, TYPE_FLOAT_LITERAL) == 0;

            bool left_numeric =
                left &&
                (is_numeric_type(left) ||
                 left_int_literal ||
                 left_float_literal);

            bool right_numeric =
                right &&
                (is_numeric_type(right) ||
                 right_int_literal ||
                 right_float_literal);

            bool left_integer =
                left &&
                (is_integer_type(left) || left_int_literal);

            bool right_integer =
                right &&
                (is_integer_type(right) || right_int_literal);

            bool compatible =
                left && right &&
                (types_compatible(left, right) ||
                 types_compatible(right, left));

            bool numeric_compatible =
                compatible ||
                (left_int_literal && right_float_literal) ||
                (left_float_literal && right_int_literal);

            /*
             * Resolve integer literals in comparisons
             * using the concrete integer operand type.
             */
            bool is_comparison =
                op == AST_OP_EQUAL ||
                op == AST_OP_NOT_EQUAL ||
                op == AST_OP_LESS ||
                op == AST_OP_LESS_EQUAL ||
                op == AST_OP_GREATER ||
                op == AST_OP_GREATER_EQUAL;

            if (is_comparison) {
                const AstExpr* literal = NULL;
                const char* expected_type = NULL;

                if (left_int_literal &&
                    is_integer_type(right)) {

                    literal = expression->binary.left;
                    expected_type = right;

                } else if (right_int_literal &&
                           is_integer_type(left)) {

                    literal = expression->binary.right;
                    expected_type = left;
                }

                if (literal && expected_type) {
                    if (literal->kind == AST_EXPR_UNARY &&
                        literal->unary.op == AST_OP_NEGATE) {

                        semantic_model_record_expression(
                            context,
                            literal->unary.operand,
                            expected_type
                        );
                    }

                    semantic_model_record_expression(
                        context,
                        literal,
                        expected_type
                    );
                }

                /*
                 * Resolve floating-point literals in comparisons
                 * using the concrete floating-point operand type.
                 */
                const AstExpr* float_literal = NULL;
                const char* float_expected_type = NULL;

                if (left_float_literal &&
                    is_float_type(right)) {

                    float_literal = expression->binary.left;
                    float_expected_type = right;

                } else if (right_float_literal &&
                           is_float_type(left)) {

                    float_literal = expression->binary.right;
                    float_expected_type = left;
                }

                if (float_literal && float_expected_type) {
                    bool resolved = true;

                    /*
                     * Resolve the operand first when the literal
                     * is represented by unary negation.
                     */
                    if (float_literal->kind == AST_EXPR_UNARY &&
                        float_literal->unary.op == AST_OP_NEGATE) {

                        resolved =
                            semantic_model_record_expression(
                                context,
                                float_literal->unary.operand,
                                float_expected_type
                            ) != NULL;
                    }

                    if (resolved) {
                        resolved =
                            semantic_model_record_expression(
                                context,
                                float_literal,
                                float_expected_type
                            ) != NULL;
                    }

                    if (!resolved) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve comparison float literal type.",
                            NULL
                        );

                        return NULL;
                    }
                }

            }

            /*
             * Resolve integer literals in arithmetic operations
             * using the concrete integer operand type.
             */
            bool is_arithmetic =
                op == AST_OP_ADD ||
                op == AST_OP_SUB ||
                op == AST_OP_MUL ||
                op == AST_OP_DIV ||
                op == AST_OP_MOD;

            if (is_arithmetic) {
                const AstExpr* literal = NULL;
                const char* expected_type = NULL;

                if (left_int_literal &&
                    is_integer_type(right)) {

                    literal = expression->binary.left;
                    expected_type = right;

                } else if (right_int_literal &&
                           is_integer_type(left)) {

                    literal = expression->binary.right;
                    expected_type = left;
                }

                if (literal && expected_type) {
                    bool resolved = true;

                    /*
                     * Resolve the operand first when the literal
                     * is represented by unary negation.
                     */
                    if (literal->kind == AST_EXPR_UNARY &&
                        literal->unary.op == AST_OP_NEGATE) {

                        resolved =
                            semantic_model_record_expression(
                                context,
                                literal->unary.operand,
                                expected_type
                            ) != NULL;
                    }

                    if (resolved) {
                        resolved =
                            semantic_model_record_expression(
                                context,
                                literal,
                                expected_type
                            ) != NULL;
                    }

                    if (!resolved) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve arithmetic integer literal type.",
                            NULL
                        );

                        return NULL;
                    }
                }
            }

            /*
             * Resolve floating-point literals in arithmetic
             * operations using the concrete floating-point
             * operand type.
             */
            if (is_arithmetic) {
                const AstExpr* float_literal = NULL;
                const char* float_expected_type = NULL;

                if (left_float_literal &&
                    is_float_type(right)) {

                    float_literal = expression->binary.left;
                    float_expected_type = right;

                } else if (right_float_literal &&
                           is_float_type(left)) {

                    float_literal = expression->binary.right;
                    float_expected_type = left;
                }

                if (float_literal && float_expected_type) {
                    bool resolved = true;

                    if (float_literal->kind == AST_EXPR_UNARY &&
                        float_literal->unary.op == AST_OP_NEGATE) {

                        resolved =
                            semantic_model_record_expression(
                                context,
                                float_literal->unary.operand,
                                float_expected_type
                            ) != NULL;
                    }

                    if (resolved) {
                        resolved =
                            semantic_model_record_expression(
                                context,
                                float_literal,
                                float_expected_type
                            ) != NULL;
                    }

                    if (!resolved) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve arithmetic float literal type.",
                            NULL
                        );

                        return NULL;
                    }
                }
            }

            if (op == AST_OP_ADD || op == AST_OP_SUB) {
                const SemanticExpressionInfo* l_info =
                    semantic_model_get_expression_info(
                        context->analyzer->model,
                        expression->binary.left
                    );

                if (l_info && l_info->type &&
                    l_info->type->kind == SEMANTIC_TYPE_POINTER &&
                    l_info->type->element_type &&
                    l_info->type->element_type->kind != SEMANTIC_TYPE_VOID &&
                    right_integer) {

                    if (right_int_literal) {
                        const AstExpr* lit = expression->binary.right;
                        if (lit->kind == AST_EXPR_UNARY &&
                            lit->unary.op == AST_OP_NEGATE) {
                            semantic_model_record_expression(
                                context,
                                lit->unary.operand,
                                "i64"
                            );
                        }
                        semantic_model_record_expression(
                            context,
                            lit,
                            "i64"
                        );
                    }

                    return TYPE_POINTER;
                }
            }


            switch (op) {
                /* Arithmetic operators */

                case AST_OP_ADD:
                case AST_OP_SUB:
                case AST_OP_MUL:
                case AST_OP_DIV:
                case AST_OP_MOD: {
                    if (!left_numeric || !right_numeric) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Arithmetic operators require numeric operands.",
                            NULL
                        );
                        return NULL;
                    }

                    if (!numeric_compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Incompatible numeric operand types.",
                            NULL
                        );
                        return NULL;
                    }

                    if (is_float_type(left) ||
                        is_float_type(right)) {
                        return is_float_type(left) ? left : right;
                    }

                    if (left_float_literal ||
                        right_float_literal) {
                        return TYPE_FLOAT_LITERAL;
                    }

                    return left_int_literal ? right : left;
                }

                /* Logical operators */

                case AST_OP_LOGICAL_AND:
                case AST_OP_LOGICAL_OR: {
                    if (!left || !right ||
                        strcmp(left, TYPE_BOOL) != 0 ||
                        strcmp(right, TYPE_BOOL) != 0) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Logical operators require boolean operands.",
                            NULL
                        );
                        return NULL;
                    }

                    return TYPE_BOOL;
                }

                /* Equality operators */

                case AST_OP_EQUAL:
                case AST_OP_NOT_EQUAL: {
                    if (!compatible && !numeric_compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Equality operands have incompatible types.",
                            NULL
                        );
                        return NULL;
                    }

                    return TYPE_BOOL;
                }

                /* Ordering comparisons */

                case AST_OP_LESS:
                case AST_OP_LESS_EQUAL:
                case AST_OP_GREATER:
                case AST_OP_GREATER_EQUAL: {
                    if (!left_numeric ||
                        !right_numeric ||
                        !numeric_compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Ordering comparisons require compatible numeric operands.",
                            NULL
                        );
                        return NULL;
                    }

                    return TYPE_BOOL;
                }

                /* Bitwise operators */

                case AST_OP_BIT_AND:
                case AST_OP_BIT_OR: {
                    if (!left_integer ||
                        !right_integer ||
                        !compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Bitwise operators require compatible integer operands.",
                            NULL
                        );
                        return NULL;
                    }

                    return left_int_literal ? right : left;
                }

                /* Compound assignments */

                case AST_OP_ADD_ASSIGN:
                case AST_OP_SUB_ASSIGN:
                case AST_OP_MUL_ASSIGN:
                case AST_OP_DIV_ASSIGN: {
                    if (!left_numeric ||
                        !right_numeric ||
                        !numeric_compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Compound assignment requires compatible numeric operands.",
                            NULL
                        );
                        return NULL;
                    }

                    return left;
                }

                /* Assignment */

                case AST_OP_ASSIGN: {
                    if (!compatible && !numeric_compatible) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Assignment operands have incompatible types.",
                            NULL
                        );
                        return NULL;
                    }

                    return left;
                }

                default:
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Unsupported binary operator.",
                        NULL
                    );
                    return NULL;
            }
        }

        case AST_EXPR_ASSIGN: {
            const AstExpr* target = expression->binary.left;

            bool valid_target =
                is_assignable_expression(target);

            const char* root_name =
                get_assignment_root_name(target);

            const char* left = analyze_expression(
                context,
                target
            );

            const char* right = analyze_expression(
                context,
                expression->binary.right
            );

            if (!valid_target) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Invalid assignment target.",
                    NULL
                );
                return NULL;
            }

            SemanticLocalSymbol* root_symbol =
                root_name
                    ? scope_find(context->scope, root_name)
                    : NULL;

            if (root_symbol && !root_symbol->is_mutable) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Cannot assign to an immutable variable.",
                    NULL
                );
                return NULL;
            }

            if (expression->binary.op == AST_OP_ADD_ASSIGN ||
                expression->binary.op == AST_OP_SUB_ASSIGN ||
                expression->binary.op == AST_OP_MUL_ASSIGN ||
                expression->binary.op == AST_OP_DIV_ASSIGN) {

                bool left_numeric =
                    left &&
                    (is_numeric_type(left) ||
                     strcmp(left, TYPE_INT_LITERAL) == 0 ||
                     strcmp(left, TYPE_FLOAT_LITERAL) == 0);

                bool right_numeric =
                    right &&
                    (is_numeric_type(right) ||
                     strcmp(right, TYPE_INT_LITERAL) == 0 ||
                     strcmp(right, TYPE_FLOAT_LITERAL) == 0);

                bool compatible_numeric =
                    left && right &&
                    (types_compatible(left, right) ||
                     types_compatible(right, left));

                if (!left_numeric ||
                    !right_numeric ||
                    !compatible_numeric) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Compound assignment requires compatible numeric operands.",
                        NULL
                    );
                    return NULL;
                }

            } else if (left && right &&
                       !types_compatible(left, right)) {

                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Assignment type mismatch.",
                    NULL
                );
                return NULL;
            }

            /*
             * Resolve integer literals using the assignment
             * target type.
             */
            if (left &&
                right &&
                strcmp(right, TYPE_INT_LITERAL) == 0 &&
                is_integer_type(left)) {

                /*
                 * Propagate the expected type to the operand
                 * of unary negation before resolving the
                 * complete expression.
                 */
                const AstExpr* source =
                    expression->binary.right;

                if (source->kind == AST_EXPR_UNARY &&
                    source->unary.op == AST_OP_NEGATE) {

                    if (!semantic_model_record_expression(
                            context,
                            source->unary.operand,
                            left
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve assigned negated integer literal type.",
                            NULL
                        );
                    }
                }

                if (!semantic_model_record_expression(
                        context,
                        source,
                        left
                    )) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Failed to resolve assigned integer literal type.",
                        NULL
                    );
                }
            }

            /*
             * Resolve floating-point literals using
             * the assignment target type.
             */
            if (left &&
                right &&
                strcmp(right, TYPE_FLOAT_LITERAL) == 0 &&
                is_float_type(left)) {

                const AstExpr* source =
                    expression->binary.right;

                /*
                 * Propagate the expected type through
                 * unary negation before resolving the
                 * complete expression.
                 */
                if (source->kind == AST_EXPR_UNARY &&
                    source->unary.op == AST_OP_NEGATE) {

                    if (!semantic_model_record_expression(
                            context,
                            source->unary.operand,
                            left
                        )) {

                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Failed to resolve assigned negated float literal type.",
                            NULL
                        );

                        return NULL;
                    }
                }

                if (!semantic_model_record_expression(
                        context,
                        source,
                        left
                    )) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Failed to resolve assigned float literal type.",
                        NULL
                    );

                    return NULL;
                }
            }

            /*
             * Validate pointer compatibility structurally.
             */
            const SemanticExpressionInfo* left_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    target
                );

            const SemanticExpressionInfo* right_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    expression->binary.right
                );

            if (left_info && right_info &&
                left_info->type && right_info->type &&
                (left_info->type->kind == SEMANTIC_TYPE_POINTER ||
                 right_info->type->kind == SEMANTIC_TYPE_POINTER)) {

                if (left_info->type->kind != SEMANTIC_TYPE_POINTER ||
                    right_info->type->kind != SEMANTIC_TYPE_POINTER ||
                    !semantic_types_match(
                        left_info->type,
                        right_info->type
                    )) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Pointer assignment type mismatch.",
                        NULL
                    );

                    return NULL;
                }
            }

            return left;
        }

        case AST_EXPR_UNARY: {
            const char* operand = analyze_expression(
                context,
                expression->unary.operand
            );

            const SemanticExpressionInfo* operand_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    expression->unary.operand
                );

            switch (expression->unary.op) {
                case AST_OP_NEGATE:
                    if (!operand ||
                        (!is_numeric_type(operand) &&
                         strcmp(operand, TYPE_INT_LITERAL) != 0 &&
                         strcmp(operand, TYPE_FLOAT_LITERAL) != 0)) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Unary minus requires a numeric operand.",
                            NULL
                        );
                        return NULL;
                    }

                    return operand;

                case AST_OP_NOT:
                    if (!operand ||
                        strcmp(operand, TYPE_BOOL) != 0) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Logical NOT requires a boolean operand.",
                            NULL
                        );
                        return NULL;
                    }

                    return TYPE_BOOL;

                case AST_OP_ADDRESS_OF:
                    if (!operand_info ||
                        !operand_info->type ||
                        !operand_info->is_lvalue) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Address-of requires a valid lvalue.",
                            NULL
                        );
                        return NULL;
                    }

                    return TYPE_POINTER;

                case AST_OP_DEREFERENCE:
                    if (!operand_info ||
                        !operand_info->type ||
                        operand_info->type->kind !=
                            SEMANTIC_TYPE_POINTER ||
                        !operand_info->type->element_type) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Dereference requires a pointer operand.",
                            NULL
                        );
                        return NULL;
                    }

                    if (operand_info->type->element_type->kind ==
                        SEMANTIC_TYPE_POINTER) {
                        return TYPE_POINTER;
                    }

                    return operand_info->type->element_type->name;

                default:
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Unsupported unary operator.",
                        NULL
                    );
                    return NULL;
            }
        }

        case AST_EXPR_CALL:
            return analyze_call(context, expression);

        case AST_EXPR_STRUCT_INIT: {
            const char* type_name = expression->struct_init.type_name;

            const AstStruct* structure =
                find_struct(context, type_name);

            if (!structure) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Unknown struct type in initializer.",
                    NULL
                );
                return NULL;
            }

            /* Validate supplied fields. */
            for (const AstStructInitField* field =
                     expression->struct_init.fields;
                 field;
                 field = field->next) {

                const AstField* definition = find_struct_field(
                    structure,
                    field->name
                );

                if (!definition) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Unknown field in struct initializer.",
                        NULL
                    );
        
                    analyze_expression(context, field->value);
                    continue;
                }

                /* Detect duplicate initializer fields. */
                for (const AstStructInitField* other = field->next;
                     other;
                     other = other->next) {
        
                    if (other->name && field->name &&
                        strcmp(other->name, field->name) == 0) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Duplicate field in struct initializer.",
                            NULL
                        );
                        break;
                    }
                }

                if (definition->type &&
                    definition->type->kind == AST_TYPE_ARRAY) {

                    if (!analyze_array_initializer(
                            context,
                            definition->type,
                            field->value
                        )) {
                        continue;
                    }

                } else {
                    const char* expected =
                        get_type_name(definition->type);

                    const char* actual = analyze_expression(
                        context,
                        field->value
                    );

                    /*
                     * Resolve integer and float literals
                     * using the declared struct field type.
                     */
                    if (expected && actual) {

                        bool integer_literal =
                            strcmp(actual, TYPE_INT_LITERAL) == 0 &&
                            is_integer_type(expected);

                        bool float_literal =
                            strcmp(actual, TYPE_FLOAT_LITERAL) == 0 &&
                            is_float_type(expected);

                        if (integer_literal || float_literal) {

                            /*
                             * Propagate the expected type
                             * through unary negation.
                             */
                            if (field->value->kind == AST_EXPR_UNARY &&
                                field->value->unary.op == AST_OP_NEGATE) {

                                semantic_model_record_expression(
                                    context,
                                    field->value->unary.operand,
                                    expected
                                );
                            }

                            /*
                             * Resolve the complete expression.
                             */
                            semantic_model_record_expression(
                                context,
                                field->value,
                                expected
                            );

                            actual = expected;
                        }
                    }

                    if (expected && actual &&
                        !types_compatible(expected, actual)) {
                        semantic_error(
                            context->analyzer,
                            expression->location,
                            "Initializer field type mismatch.",
                            NULL
                        );
                    }
                }
            }

            /* Ensure every declared field was initialized. */
            for (const AstField* definition = structure->fields;
                 definition;
                 definition = definition->next) {

                bool found = false;

                for (const AstStructInitField* field =
                         expression->struct_init.fields;
                     field;
                     field = field->next) {

                    if (field->name && definition->name &&
                        strcmp(field->name, definition->name) == 0) {
                        found = true;
                        break;
                    }
                }

                if (!found) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Missing field in struct initializer.",
                        NULL
                    );
                }
            }

            return structure->name;
        }

        case AST_EXPR_MEMBER: {
            if (expression->member.is_variant_access) {
                const AstExpr* object =
                    expression->member.object;

                if (!object ||
                    object->kind != AST_EXPR_IDENTIFIER) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Enum variant must use an enum type name.",
                        NULL
                    );
                    return NULL;
                }

                const char* enum_name = object->identifier;

                const AstEnum* enumeration =
                    find_enum(context, enum_name);

                if (!enumeration) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Unknown enum type.",
                        NULL
                    );
                    return NULL;
                }

                if (!enum_has_variant(
                        enumeration,
                        expression->member.member_name)) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Unknown variant in enum.",
                        NULL
                    );
                    return NULL;
                }

                return enumeration->name;
            }

            analyze_expression(
                context,
                expression->member.object
            );

            AstType* inferred_object_type =
                infer_expression_type(
                    context,
                    expression->member.object
                );

            if (!inferred_object_type)
                return NULL;

            const AstType* struct_type =
                inferred_object_type;

            if (struct_type->kind == AST_TYPE_POINTER) {
                struct_type = struct_type->element_type;
            }

            const char* object_type =
                get_type_name(struct_type);

            if (!object_type) {
                ast_type_free(inferred_object_type);
                return NULL;
            }

            const AstStruct* structure =
                find_struct(context, object_type);

            if (!structure) {
                ast_type_free(inferred_object_type);

                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Field access requires a struct value or pointer.",
                    NULL
                );

                return NULL;
            }

            const AstField* field =
                find_struct_field(
                    structure,
                    expression->member.member_name
                );

            if (!field) {
                ast_type_free(inferred_object_type);

                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Unknown field in struct.",
                    NULL
                );

                return NULL;
            }

            const char* field_type =
                get_type_name(field->type);

            ast_type_free(inferred_object_type);

            return field_type;

        }

        case AST_EXPR_INDEX: {

            /*
             * Analyze the indexed object first.
             * This registers its SemanticExpressionInfo
             * and resolves identifiers in the SemanticModel.
             */
            analyze_expression(
                context,
                expression->index.object
            );

            const AstType* array_type =
                get_array_type_from_expression(
                    context,
                    expression->index.object
                );

            const char* index_type = analyze_expression(
                context,
                expression->index.index
            );

            /*
             * Resolve integer literal indices to i64.
             * This gives the IR Builder a concrete integer type
             * when generating the array GEP instruction.
             */
            if (index_type &&
                strcmp(index_type, TYPE_INT_LITERAL) == 0) {

                const AstExpr* index_expression =
                    expression->index.index;

                bool resolved = true;

                /*
                 * Resolve the operand first for negative indices.
                 */
                if (index_expression->kind == AST_EXPR_UNARY &&
                    index_expression->unary.op == AST_OP_NEGATE) {

                    resolved =
                        semantic_model_record_expression(
                            context,
                            index_expression->unary.operand,
                            "i64"
                        ) != NULL;
                }

                if (resolved) {
                    resolved =
                        semantic_model_record_expression(
                            context,
                            index_expression,
                            "i64"
                        ) != NULL;
                }

                if (!resolved) {
                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Failed to resolve integer array index type.",
                        NULL
                    );
                    return NULL;
                }

                index_type = "i64";
            }

            if (!array_type ||
                (array_type->kind != AST_TYPE_ARRAY &&
                 array_type->kind != AST_TYPE_POINTER) ||
                !array_type->element_type) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Indexing requires an array or pointer value.",
                    NULL
                );
                return NULL;
            }

            if (array_type->kind == AST_TYPE_POINTER &&
                array_type->element_type &&
                array_type->element_type->kind == AST_TYPE_NAMED &&
                array_type->element_type->name &&
                strcmp(array_type->element_type->name, "void") == 0) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Cannot index into a *void pointer.",
                    NULL
                );
                return NULL;
            }

            if (!index_type ||
                (!is_integer_type(index_type) &&
                 strcmp(index_type, TYPE_INT_LITERAL) != 0)) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Array index must be an integer.",
                    NULL
                );
                return NULL;
            }

            long long index = 0;

            if (array_type->kind == AST_TYPE_ARRAY &&
                get_integer_literal_value(
                    expression->index.index,
                    &index
                )) {

                if (index < 0 ||
                    (unsigned long long)index >=
                        array_type->array_size) {

                    semantic_error(
                        context->analyzer,
                        expression->location,
                        "Array index is out of bounds.",
                        NULL
                    );
                    return NULL;
                }
            }

            return get_type_name(array_type->element_type);
        }

        case AST_EXPR_CAST: {
            const char* source_type = analyze_expression(
                context,
                expression->cast.expression
            );

            if (!is_valid_declared_type(context, expression->cast.target_type)) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Invalid target type in 'as' cast.",
                    NULL
                );
                return NULL;
            }

            const char* target_name = get_type_name(expression->cast.target_type);
            if (!source_type || !target_name) {
                return NULL;
            }

            const SemanticExpressionInfo* src_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    expression->cast.expression
                );

            bool source_is_ptr =
                (src_info && src_info->type &&
                 src_info->type->kind == SEMANTIC_TYPE_POINTER) ||
                (source_type && source_type[0] == '*');

            bool source_ok = is_numeric_type(source_type) ||
                             strcmp(source_type, TYPE_INT_LITERAL) == 0 ||
                             strcmp(source_type, TYPE_FLOAT_LITERAL) == 0 ||
                             strcmp(source_type, "char") == 0 ||
                             strcmp(source_type, "string") == 0 ||
                             source_is_ptr;

            bool target_ok = is_numeric_type(target_name) ||
                             strcmp(target_name, "char") == 0 ||
                             strcmp(target_name, "string") == 0 ||
                             expression->cast.target_type->kind == AST_TYPE_POINTER;


            if (!source_ok || !target_ok) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Unsupported cast between these types.",
                    NULL
                );
                return NULL;
            }

            if (strcmp(source_type, TYPE_INT_LITERAL) == 0 && is_integer_type(target_name)) {
                semantic_model_record_expression(
                    context,
                    expression->cast.expression,
                    target_name
                );
            } else if (strcmp(source_type, TYPE_INT_LITERAL) == 0 &&
                       expression->cast.target_type->kind == AST_TYPE_POINTER) {
                semantic_model_record_expression(
                    context,
                    expression->cast.expression,
                    "i64"
                );
            } else if (strcmp(source_type, TYPE_FLOAT_LITERAL) == 0 && is_float_type(target_name)) {
                semantic_model_record_expression(
                    context,
                    expression->cast.expression,
                    target_name
                );
            }

            return target_name;
        }

        case AST_EXPR_ARRAY:
            for (size_t i = 0;
                 i < expression->array.element_count;
                 i++) {
                analyze_expression(
                    context,
                    expression->array.elements[i]
                );
            }
            return NULL;

        case AST_EXPR_RANGE: {
            const char* start_type = analyze_expression(
                context,
                expression->range.start
            );

            const char* end_type = analyze_expression(
                context,
                expression->range.end
            );

            bool start_ok = start_type &&
                (is_integer_type(start_type) ||
                 strcmp(start_type, TYPE_INT_LITERAL) == 0);

            bool end_ok = end_type &&
                (is_integer_type(end_type) ||
                 strcmp(end_type, TYPE_INT_LITERAL) == 0);

            if (!start_ok || !end_ok) {
                semantic_error(
                    context->analyzer,
                    expression->location,
                    "Range bounds must be integers.",
                    NULL
                );
                return NULL;
            }

            if (strcmp(start_type, TYPE_INT_LITERAL) == 0) {
                if (expression->range.start->kind == AST_EXPR_UNARY &&
                    expression->range.start->unary.op == AST_OP_NEGATE) {
                    semantic_model_record_expression(
                        context,
                        expression->range.start->unary.operand,
                        "i64"
                    );
                }
                semantic_model_record_expression(
                    context,
                    expression->range.start,
                    "i64"
                );
            }

            if (strcmp(end_type, TYPE_INT_LITERAL) == 0) {
                if (expression->range.end->kind == AST_EXPR_UNARY &&
                    expression->range.end->unary.op == AST_OP_NEGATE) {
                    semantic_model_record_expression(
                        context,
                        expression->range.end->unary.operand,
                        "i64"
                    );
                }
                semantic_model_record_expression(
                    context,
                    expression->range.end,
                    "i64"
                );
            }

            return "<range>";
        }

        default:
            return NULL;
    }
}

static SemanticType* semantic_model_resolve_inferred_type(
    SemanticModel* model,
    const AstType* source_type
);

static void semantic_model_clear_initializer_fields(
    SemanticInitializerField* field
) {
    while (field) {
        SemanticInitializerField* next = field->next;
        free(field);
        field = next;
    }
}

static void semantic_model_clear_array_elements(
    SemanticArrayElement* element
) {
    while (element) {
        SemanticArrayElement* next = element->next;
        free(element);
        element = next;
    }
}

static SemanticExpressionInfo* semantic_model_record_expression(
    SemanticContext* context,
    const AstExpr* expression,
    const char* resolved_type
) {
    if (!context ||
        !context->analyzer ||
        !context->analyzer->model ||
        !expression) {
        return NULL;
    }

    SemanticModel* model = context->analyzer->model;

    SemanticExpressionInfo* info = NULL;

    for (SemanticExpressionInfo* current = model->expressions;
         current;
         current = current->next) {

        if (current->expression == expression) {
            info = current;
            break;
        }
    }

    if (!info) {
        info = calloc(
            1,
            sizeof(SemanticExpressionInfo)
        );

        if (!info) {
            return NULL;
        }

        info->expression = expression;

        info->next = model->expressions;
        model->expressions = info;
    }

    semantic_model_clear_initializer_fields(
        info->initializer_fields
    );

    semantic_model_clear_array_elements(
        info->array_elements
    );

    info->initializer_fields = NULL;
    info->array_elements = NULL;

    info->type = NULL;
    info->resolved_symbol = NULL;
    info->resolved_function = NULL;
    info->resolved_field = NULL;
    info->resolved_variant = NULL;

    info->operator = 0;

    info->left_operand = NULL;
    info->right_operand = NULL;
    info->unary_operand = NULL;

    info->is_lvalue = false;
    info->is_mutable = false;
    info->is_type_reference = false;

    if (expression->kind == AST_EXPR_IDENTIFIER) {
        info->resolved_symbol =
            semantic_model_lookup_symbol(
                context->model_scope,
                expression->identifier
            );

        if (info->resolved_symbol) {
            info->type = info->resolved_symbol->type;

            info->is_lvalue = true;
            info->is_mutable =
                info->resolved_symbol->is_mutable;
        }
    }

    if (expression->kind == AST_EXPR_CALL) {
        info->resolved_function =
            semantic_model_resolve_call(
                model,
                expression
            );
    }

    if (expression->kind == AST_EXPR_MEMBER) {

        if (expression->member.is_variant_access) {

            SemanticEnum* enumeration =
                semantic_model_find_enum(
                    model,
                    resolved_type
                );

            if (enumeration) {
                for (SemanticEnumVariant* variant =
                         enumeration->variants;
                     variant;
                     variant = variant->next) {

                    if (variant->name &&
                        expression->member.member_name &&
                        strcmp(
                            variant->name,
                            expression->member.member_name
                        ) == 0) {

                        info->resolved_variant = variant;
                        info->type = enumeration->type;
                        info->is_type_reference = true;
                        break;
                    }
                }
            }

        } else {

            const SemanticExpressionInfo* object_info =
                semantic_model_get_expression_info(
                    model,
                    expression->member.object
                );

            if (object_info && object_info->type) {

                SemanticType* struct_type =
                    object_info->type;

                if (struct_type->kind ==
                    SEMANTIC_TYPE_POINTER) {

                    struct_type =
                        struct_type->element_type;
                }

                if (!struct_type ||
                    struct_type->kind !=
                        SEMANTIC_TYPE_STRUCT) {
                    return NULL;
                }

                SemanticStruct* structure =
                    semantic_model_find_struct(
                        model,
                        struct_type->name
                    );

                if (structure) {
                    for (SemanticField* field =
                             structure->fields;
                         field;
                         field = field->next) {

                        if (field->name &&
                            expression->member.member_name &&
                            strcmp(
                                field->name,
                                expression->member.member_name
                            ) == 0) {

                            info->resolved_field = field;
                            info->type = field->type;

                            info->is_lvalue = true;

                            info->is_mutable =
                                object_info->is_mutable;

                            break;
                        }
                    }
                }
            }
        }
    }

    if (expression->kind == AST_EXPR_INDEX) {

        const SemanticExpressionInfo* object_info =
            semantic_model_get_expression_info(
                model,
                expression->index.object
            );

        if (object_info &&
            object_info->type &&
            (object_info->type->kind == SEMANTIC_TYPE_ARRAY ||
             object_info->type->kind == SEMANTIC_TYPE_POINTER)) {

            info->type =
                object_info->type->element_type;

            /*
             * An indexed array element is an lvalue.
             */
            info->is_lvalue = true;

            info->is_mutable =
                object_info->is_mutable;
        }
    }

    if (expression->kind == AST_EXPR_CAST) {
        info->type = semantic_model_resolve_ast_type(
            model,
            expression->cast.target_type
        );
    }
   
    if (expression->kind == AST_EXPR_UNARY) {

        const SemanticExpressionInfo* operand_info =
            semantic_model_get_expression_info(
                model,
                expression->unary.operand
            );

        if (operand_info) {

            if (expression->unary.op ==
                AST_OP_DEREFERENCE) {

                if (operand_info->type &&
                    operand_info->type->kind ==
                        SEMANTIC_TYPE_POINTER) {

                    info->type =
                        operand_info->type->element_type;

                    info->is_lvalue = true;
                    info->is_mutable = true;
                }

            } else if (expression->unary.op ==
                       AST_OP_ADDRESS_OF) {

                if (operand_info->is_lvalue &&
                    operand_info->type) {

                    SemanticType* pointer_type =
                        calloc(1, sizeof(SemanticType));

                    if (pointer_type) {

                        pointer_type->kind =
                            SEMANTIC_TYPE_POINTER;

                        pointer_type->element_type =
                            operand_info->type;

                        pointer_type->next =
                            model->types;

                        model->types = pointer_type;

                        info->type = pointer_type;
                    }
                }
            }
        }
    }

    if (expression->kind == AST_EXPR_ASSIGN) {

        const AstExpr* target = expression->binary.left;

        const SemanticExpressionInfo* target_info =
            semantic_model_get_expression_info(
                model,
                target
            );

        const AstExpr* root = target;

        while (root) {

            if (root->kind == AST_EXPR_MEMBER &&
                !root->member.is_variant_access) {

                root = root->member.object;
                continue;
            }

            if (root->kind == AST_EXPR_INDEX) {

                root = root->index.object;
                continue;
            }

            break;
        }

        if (target_info) {

            info->type = target_info->type;

            info->resolved_field =
                target_info->resolved_field;

            info->is_mutable =
                target_info->is_mutable;
        }

        if (root && root->kind == AST_EXPR_IDENTIFIER) {

            const SemanticExpressionInfo* root_info =
                semantic_model_get_expression_info(
                    model,
                    root
                );

            if (root_info) {
                info->resolved_symbol =
                    root_info->resolved_symbol;

                info->is_mutable =
                    root_info->is_mutable;
            }
        }

        info->is_lvalue = false;
    }

    if (expression->kind == AST_EXPR_STRUCT_INIT) {

        SemanticStruct* structure =
            semantic_model_find_struct(
                model,
                expression->struct_init.type_name
            );

        if (structure) {

            info->type = structure->type;

            SemanticInitializerField** field_tail =
                &info->initializer_fields;

            for (
                const AstStructInitField* source_field =
                    expression->struct_init.fields;
                source_field;
                source_field = source_field->next
            ) {

                SemanticField* resolved_field =
                    structure->fields;

                while (resolved_field) {

                    if (resolved_field->name &&
                        source_field->name &&
                        strcmp(
                            resolved_field->name,
                            source_field->name
                        ) == 0) {

                        break;
                    }

                    resolved_field =
                        resolved_field->next;
                }

                SemanticInitializerField* field =
                    calloc(
                        1,
                        sizeof(SemanticInitializerField)
                    );

                if (!field) {
                    break;
                }

                field->declaration = source_field;

                field->resolved_field =
                    resolved_field;

                field->value_expression =
                    source_field->value;

                const SemanticExpressionInfo* value_info =
                    semantic_model_get_expression_info(
                        model,
                        source_field->value
                    );

                if (value_info) {
                    field->value_type =
                        value_info->type;
                }

                *field_tail = field;
                field_tail = &field->next;
            }
        }
    }

    if (expression->kind == AST_EXPR_ARRAY) {

        SemanticArrayElement** element_tail =
            &info->array_elements;

        for (size_t i = 0;
             i < expression->array.element_count;
             i++) {

            const AstExpr* source_element =
                expression->array.elements[i];

            SemanticArrayElement* element =
                calloc(
                    1,
                    sizeof(SemanticArrayElement)
                );

            if (!element) {
                break;
            }

            element->index = i;
            element->expression = source_element;

            const SemanticExpressionInfo* element_info =
                semantic_model_get_expression_info(
                    model,
                    source_element
                );

            if (element_info) {
                element->type = element_info->type;
            }

            if (!element->type) {

                AstType* inferred_element_type =
                    infer_expression_type(
                        context,
                        source_element
                    );

                if (inferred_element_type) {

                    element->type =
                        semantic_model_resolve_inferred_type(
                            model,
                            inferred_element_type
                        );

                    ast_type_free(
                        inferred_element_type
                    );
                }
            }

            *element_tail = element;
            element_tail = &element->next;
        }
    }

    if (expression->kind == AST_EXPR_ARRAY &&
        !info->type) {

        AstType* inferred_array_type =
            infer_expression_type(
                context,
                expression
            );

        if (inferred_array_type) {

            info->type =
                semantic_model_resolve_inferred_type(
                    model,
                    inferred_array_type
                );

            ast_type_free(
                inferred_array_type
            );
        }
    }

    if (expression->kind == AST_EXPR_BINARY) {

        info->operator = expression->binary.op;

        info->left_operand =
            expression->binary.left;

        info->right_operand =
            expression->binary.right;

        if ((expression->binary.op == AST_OP_ADD ||
             expression->binary.op == AST_OP_SUB) &&
            !info->type) {
            const SemanticExpressionInfo* l_info =
                semantic_model_get_expression_info(
                    model,
                    expression->binary.left
                );
            if (l_info && l_info->type &&
                l_info->type->kind == SEMANTIC_TYPE_POINTER) {
                info->type = l_info->type;
            }
        }
    }

    if (expression->kind == AST_EXPR_UNARY) {

        info->operator = expression->unary.op;

        info->unary_operand =
            expression->unary.operand;
    }

    /*
     * Resolve call expression types from the actual
     * function signature. This is required for pointer
     * return types, which cannot be resolved by name.
     */
    if (!info->type &&
        expression->kind == AST_EXPR_CALL) {

        SemanticFunction* called_function =
            semantic_model_resolve_call(
                model,
                expression
            );

        if (called_function &&
            called_function->return_type) {

            info->type =
                called_function->return_type;
        }
    }

    if (!info->type && resolved_type) {
        info->type = semantic_model_find_type(
            model,
            resolved_type
        );
    }

    return info;
}

static const char* analyze_expression(
    SemanticContext* context,
    const AstExpr* expression
) {
    const char* resolved_type =
        analyze_expression_impl(
            context,
            expression
        );

    if (expression) {
        semantic_model_record_expression(
            context,
            expression,
            resolved_type
        );
    }

    return resolved_type;
}

static bool analyze_array_initializer(
    SemanticContext* context,
    const AstType* expected_type,
    const AstExpr* initializer
) {
    if (!expected_type ||
        expected_type->kind != AST_TYPE_ARRAY ||
        !initializer ||
        initializer->kind != AST_EXPR_ARRAY) {

        semantic_error(
            context->analyzer,
            initializer ? initializer->location : (AstLocation){0},
            "Invalid array initializer.",
            NULL
        );

        return false;
    }

    bool valid = true;

    if (initializer->array.element_count !=
        expected_type->array_size) {

        semantic_error(
            context->analyzer,
            initializer->location,
            "Array initializer size mismatch.",
            NULL
        );

        valid = false;
    }

    const AstType* element_type =
        expected_type->element_type;

    for (size_t i = 0;
         i < initializer->array.element_count;
         i++) {

        const AstExpr* element =
            initializer->array.elements[i];

        if (element_type &&
            element_type->kind == AST_TYPE_ARRAY) {

            if (!analyze_array_initializer(
                    context,
                    element_type,
                    element
                )) {
                valid = false;
            }

            continue;
        }

        const char* expected_name =
            get_type_name(element_type);

        const char* actual_name =
            analyze_expression(context, element);

        /*
         * Resolve array element literals using
         * the declared element type.
         */
        if (expected_name && actual_name) {

            bool integer_literal =
                strcmp(actual_name, TYPE_INT_LITERAL) == 0 &&
                is_integer_type(expected_name);

            bool float_literal =
                strcmp(actual_name, TYPE_FLOAT_LITERAL) == 0 &&
                is_float_type(expected_name);

            if (integer_literal || float_literal) {

                if (element->kind == AST_EXPR_UNARY &&
                    element->unary.op == AST_OP_NEGATE) {

                    semantic_model_record_expression(
                        context,
                        element->unary.operand,
                        expected_name
                    );
                }

                semantic_model_record_expression(
                    context,
                    element,
                    expected_name
                );

                actual_name = expected_name;
            }
        }

        if (expected_name &&
            actual_name &&
            !types_compatible(expected_name, actual_name)) {

            semantic_error(
                context->analyzer,
                element->location,
                "Array element type mismatch.",
                NULL
            );

            valid = false;
        }
    }

    return valid;
}

/* =====================================================
   SemanticModel scope management
   ===================================================== */

static SemanticScope* semantic_model_create_scope(
    SemanticModel* model,
    SemanticScope* parent,
    const AstStmt* owner_statement,
    SemanticFunction* function
) {
    if (!model || !parent) {
        return NULL;
    }

    SemanticScope* scope = calloc(1, sizeof(SemanticScope));

    if (!scope) {
        return NULL;
    }

    scope->owner_statement = owner_statement;
    scope->function = function;
    scope->parent = parent;

    if (!parent->first_child) {
        parent->first_child = scope;
    } else {
        SemanticScope* current = parent->first_child;

        while (current->next_sibling) {
            current = current->next_sibling;
        }

        current->next_sibling = scope;
    }

    return scope;
}

static bool semantic_model_add_symbol(
    SemanticScope* scope,
    SemanticSymbolKind kind,
    const char* name,
    SemanticType* type,
    bool is_mutable,
    const AstStmt* declaration
) {
    if (!scope || !name || !type) {
        return false;
    }

    SemanticSymbol* symbol = calloc(1, sizeof(SemanticSymbol));

    if (!symbol) {
        return false;
    }

    symbol->kind = kind;
    symbol->name = name;
    symbol->type = type;
    symbol->is_mutable = is_mutable;
    symbol->declaration = declaration;
    symbol->scope = scope;

    if (!scope->symbols) {
        scope->symbols = symbol;
    } else {
        SemanticSymbol* current = scope->symbols;

        while (current->next) {
            current = current->next;
        }

        current->next = symbol;
    }

    return true;
}

/* =====================================================
   Statement analysis
   ===================================================== */

static SemanticType* semantic_model_resolve_ast_type(
    SemanticModel* model,
    const AstType* source_type
);

static SemanticType* semantic_model_resolve_inferred_type(
    SemanticModel* model,
    const AstType* source_type
);

static void analyze_statement(
    SemanticContext* context,
    const AstStmt* statement
);

static void analyze_block(
    SemanticContext* context,
    const AstStmt* statement
) {
    SemanticLocalScope child;
    scope_init(&child, context->scope);

    SemanticScope* model_child =
        semantic_model_create_scope(
            context->analyzer->model,
            context->model_scope,
            statement,
            context->model_scope
                ? context->model_scope->function
                : NULL
        );

    SemanticScope* previous_model_scope =
        context->model_scope;

    if (model_child) {
        context->model_scope = model_child;
    }

    SemanticLocalScope* previous = context->scope;
    context->scope = &child;

    for (const AstStmtList* item = statement->block.statements;
         item;
         item = item->next) {
        analyze_statement(context, item->statement);
    }

    context->scope = previous;
    context->model_scope = previous_model_scope;
    scope_destroy(&child);
}

static void analyze_statement(
    SemanticContext* context,
    const AstStmt* statement
) {
    if (!statement) {
        return;
    }

    switch (statement->kind) {
        case AST_STMT_BLOCK:
            analyze_block(context, statement);
            break;

        case AST_STMT_LET:
        case AST_STMT_CONST: {
            const AstType* declared_ast_type =
                statement->variable.type;

            const char* declared_type =
                get_type_name(declared_ast_type);

            const AstExpr* initializer =
                statement->variable.initializer;

            const char* actual_type =
                analyze_expression(
                    context,
                    statement->variable.initializer
                );

            AstType* inferred_type = NULL;

            if (!statement->variable.type &&
                statement->variable.initializer &&
                statement->variable.initializer->kind ==
                    AST_EXPR_ARRAY) {

                inferred_type = infer_expression_type(
                    context,
                    statement->variable.initializer
                );

                if (!inferred_type) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Cannot infer a consistent array type.",
                        NULL
                    );
                }
            }

            if (initializer) {
                if (initializer->kind == AST_EXPR_ARRAY) {
                    if (declared_ast_type &&
                        declared_ast_type->kind == AST_TYPE_ARRAY) {

                        analyze_array_initializer(
                            context,
                            declared_ast_type,
                            initializer
                        );

                    }
                } else {
                    actual_type = analyze_expression(
                        context,
                        initializer
                    );

                    if (declared_ast_type &&
                        declared_ast_type->kind == AST_TYPE_ARRAY) {

                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Array type requires an array initializer.",
                            NULL
                        );
                    }
                }
            }

            /*
             * Resolve integer literal initializers using the
             * declared integer type.
             */
            if (declared_type &&
                initializer &&
                actual_type &&
                strcmp(actual_type, TYPE_INT_LITERAL) == 0 &&
                is_integer_type(declared_type)) {

                SemanticType* expected_type =
                    semantic_model_find_type(
                        context->analyzer->model,
                        declared_type
                    );

                long long literal_value = 0;

                bool valid_literal =
                    expected_type &&
                    expected_type->kind == SEMANTIC_TYPE_INTEGER &&
                    get_integer_literal_value(
                        initializer,
                        &literal_value
                    );

                if (valid_literal) {
                    unsigned int width = expected_type->bit_width;

                    if (expected_type->is_signed) {
                        long long minimum =
                            width == 64
                                ? LLONG_MIN
                                : -(1LL << (width - 1));

                        long long maximum =
                            width == 64
                                ? LLONG_MAX
                                : (1LL << (width - 1)) - 1;

                        valid_literal =
                            literal_value >= minimum &&
                            literal_value <= maximum;

                    } else {
                        valid_literal =
                            literal_value >= 0;

                        if (valid_literal && width < 64) {
                            unsigned long long maximum =
                                (1ULL << width) - 1ULL;

                            valid_literal =
                                (unsigned long long)literal_value <=
                                maximum;
                        }
                    }
                }

                if (!valid_literal) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Integer literal initializer is out of range for '%s'.",
                        declared_type
                    );

                } else {
                    if (initializer->kind == AST_EXPR_UNARY &&
                        initializer->unary.op == AST_OP_NEGATE) {

                        if (!semantic_model_record_expression(
                                context,
                                initializer->unary.operand,
                                declared_type
                            )) {

                            semantic_error(
                                context->analyzer,
                                statement->location,
                                "Failed to resolve negated integer initializer type.",
                                NULL
                            );
                        }
                    }

                    if (!semantic_model_record_expression(
                            context,
                            initializer,
                            declared_type
                        )) {

                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Failed to resolve integer initializer type.",
                            NULL
                        );
                    }
                }
            }

            /*
             * Resolve floating-point literal initializers
             * using the declared floating-point type.
             */
            if (declared_type &&
                initializer &&
                actual_type &&
                strcmp(actual_type, TYPE_FLOAT_LITERAL) == 0 &&
                is_float_type(declared_type)) {

                SemanticType* expected_type =
                    semantic_model_find_type(
                        context->analyzer->model,
                        declared_type
                    );

                bool valid_literal =
                    expected_type &&
                    expected_type->kind == SEMANTIC_TYPE_FLOAT;

                if (!valid_literal) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Invalid floating-point initializer type for '%s'.",
                        statement->variable.name
                    );

                } else {
                    bool resolved = true;

                    /*
                     * Resolve the operand first when the
                     * initializer is a negated float literal.
                     */
                    if (initializer->kind == AST_EXPR_UNARY &&
                        initializer->unary.op == AST_OP_NEGATE) {

                        resolved =
                            semantic_model_record_expression(
                                context,
                                initializer->unary.operand,
                                declared_type
                            ) != NULL;
                    }

                    if (resolved) {
                        resolved =
                            semantic_model_record_expression(
                                context,
                                initializer,
                                declared_type
                            ) != NULL;
                    }

                    if (!resolved) {
                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Failed to resolve floating-point initializer type.",
                            NULL
                        );
                    }
                }
            }

            if (declared_type && actual_type &&
                !types_compatible(declared_type, actual_type)) {

                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Initializer type mismatch for '%s'.",
                    statement->variable.name
                );
            }

            /*
             * Validate pointer initializer types structurally.
             */
            if (declared_ast_type &&
                initializer &&
                initializer->kind != AST_EXPR_ARRAY) {

                SemanticType* expected_semantic_type =
                    semantic_model_resolve_ast_type(
                        context->analyzer->model,
                        declared_ast_type
                    );

                const SemanticExpressionInfo* actual_info =
                    semantic_model_get_expression_info(
                        context->analyzer->model,
                        initializer
                    );

                if (expected_semantic_type &&
                    actual_info &&
                    actual_info->type &&
                    expected_semantic_type->kind ==
                        SEMANTIC_TYPE_POINTER &&
                    actual_info->type->kind ==
                        SEMANTIC_TYPE_POINTER &&
                    !semantic_types_match(
                        expected_semantic_type,
                        actual_info->type
                    )) {

                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Initializer pointer type mismatch for '%s'.",
                        statement->variable.name
                    );
                }
            }

            const char* final_type =
                declared_type ? declared_type : actual_type;

            if (!declared_type && actual_type) {
                if (strcmp(actual_type, TYPE_INT_LITERAL) == 0) {
                    final_type = "i32";
                } else if (
                    strcmp(actual_type, TYPE_FLOAT_LITERAL) == 0
                ) {
                    final_type = "f64";
                }
            }

            if (!scope_define(
                    context->scope,
                    statement->variable.name,
                    final_type,
                    statement->variable.type,
                    statement->kind == AST_STMT_LET)) {

                ast_type_free(inferred_type);

                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Duplicate variable '%s' in the same scope.",
                    statement->variable.name
                );

            } else {
                SemanticLocalSymbol* symbol = scope_find_local(
                    context->scope,
                    statement->variable.name
                );

                if (symbol) {
                    symbol->inferred_type = inferred_type;
                } else {
                    ast_type_free(inferred_type);
                }

                if (context->model_scope) {
                    SemanticType* model_type = NULL;

                    if (declared_ast_type) {
                        model_type =
                            semantic_model_resolve_ast_type(
                                context->analyzer->model,
                                declared_ast_type
                            );
                    } else if (inferred_type) {
                        model_type =
                            semantic_model_resolve_inferred_type(
                                context->analyzer->model,
                                inferred_type
                            );
                    } else if (final_type) {
                        model_type =
                            semantic_model_find_type(
                                context->analyzer->model,
                                final_type
                            );
                    }

                    if (!model_type ||
                        !semantic_model_add_symbol(
                            context->model_scope,
                            statement->kind == AST_STMT_LET
                                ? SEMANTIC_SYMBOL_VARIABLE
                                : SEMANTIC_SYMBOL_CONSTANT,
                            statement->variable.name,
                            model_type,
                            statement->kind == AST_STMT_LET,
                            statement
                        )) {

                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Failed to register local symbol in SemanticModel.",
                            NULL
                        );
                    }
                }
            }

            break;
        }

        case AST_STMT_IF: {
            const char* condition = analyze_expression(
                context,
                statement->if_stmt.condition
            );

            if (condition &&
                strcmp(condition, TYPE_BOOL) != 0) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "If condition must be boolean.",
                    NULL
                );
            }

            analyze_statement(
                context,
                statement->if_stmt.then_branch
            );

            analyze_statement(
                context,
                statement->if_stmt.else_branch
            );
            break;
        }

        case AST_STMT_WHILE: {
            const char* condition = analyze_expression(
                context,
                statement->while_stmt.condition
            );

            if (condition &&
                strcmp(condition, TYPE_BOOL) != 0) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "While condition must be boolean.",
                    NULL
                );
            }
            context->loop_depth++;

            analyze_statement(
                context,
                statement->while_stmt.body
            );

            context->loop_depth--;

            break;
        }

        case AST_STMT_FOR: {
            SemanticLocalScope child;
            scope_init(&child, context->scope);

            SemanticLocalScope* previous = context->scope;
            context->scope = &child;

            SemanticScope* previous_model_scope =
                context->model_scope;

            SemanticScope* model_loop_scope = NULL;

            if (context->model_scope) {
                model_loop_scope =
                    semantic_model_create_scope(
                        context->analyzer->model,
                        context->model_scope,
                        statement,
                        context->model_scope->function
                    );

                if (!model_loop_scope) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Failed to create for-loop scope in SemanticModel.",
                        NULL
                    );
                } else {
                    context->model_scope =
                        model_loop_scope;
                }
            }

            bool is_range =
                statement->for_stmt.iterable &&
                statement->for_stmt.iterable->kind == AST_EXPR_RANGE;

            AstType* iterable_type = NULL;
            AstType* range_elem_type = NULL;
            const AstType* element_type = NULL;

            if (is_range) {
                const char* rtype = analyze_expression(
                    context,
                    statement->for_stmt.iterable
                );

                if (rtype) {
                    range_elem_type = semantic_type_new_named("i64");
                    element_type = range_elem_type;
                }
            } else {
                iterable_type = infer_expression_type(
                    context,
                    statement->for_stmt.iterable
                );

                if (!iterable_type ||
                    iterable_type->kind != AST_TYPE_ARRAY ||
                    !iterable_type->element_type) {

                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "For loop requires an array iterable.",
                        NULL
                    );

                } else {
                    element_type = iterable_type->element_type;
                }
            }

            SemanticType* model_loop_type = element_type
                ? semantic_model_resolve_inferred_type(
                    context->analyzer->model,
                    element_type
                )
                : NULL;

            AstType* loop_variable_type = element_type
                ? semantic_type_clone(element_type)
                : NULL;

            if (!scope_define(
                    context->scope,
                    statement->for_stmt.variable,
                    NULL,
                    NULL,
                    !is_range)) {

                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Duplicate loop variable '%s'.",
                    statement->for_stmt.variable
                );

                ast_type_free(loop_variable_type);

            } else {
                SemanticLocalSymbol* symbol = scope_find_local(
                    context->scope,
                    statement->for_stmt.variable
                );

                if (symbol) {
                    symbol->inferred_type = loop_variable_type;
                } else {
                    ast_type_free(loop_variable_type);
                }

                if (model_loop_scope) {
                    if (!model_loop_type ||
                        !semantic_model_add_symbol(
                            model_loop_scope,
                            SEMANTIC_SYMBOL_LOOP_VARIABLE,
                            statement->for_stmt.variable,
                            model_loop_type,
                            !is_range,
                            statement
                        )) {

                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Failed to register loop variable in SemanticModel.",
                            NULL
                        );
                    }
                }
            }

            ast_type_free(iterable_type);
            ast_type_free(range_elem_type);

            context->loop_depth++;

            analyze_statement(
                context,
                statement->for_stmt.body
            );

            context->loop_depth--;
            context->scope = previous;
            context->model_scope = previous_model_scope;

            scope_destroy(&child);
            break;
        }

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            if (context->loop_depth <= 0) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "'break' or 'continue' can only be used inside a loop.",
                    NULL
                );
            }
            break;

        case AST_STMT_RETURN: {
            if (!context->inside_function) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Return statement outside a function.",
                    NULL
                );
                break;
            }

            const char* expected =
                context->expected_return_type;

            const AstExpr* value =
                statement->return_stmt.value;

            if (!expected) {
                if (value) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Void function cannot return a value.",
                        NULL
                    );
                }
                break;
            }

            if (!value) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Non-void function must return a value.",
                    NULL
                );
                break;
            }

            const char* actual = analyze_expression(
                context,
                value
            );

            if (!types_compatible(expected, actual)) {
                semantic_error(
                    context->analyzer,
                    statement->location,
                    "Return type does not match function return type.",
                    NULL
                );
                break;
            }

            SemanticType* expected_semantic_type =
                semantic_model_resolve_ast_type(
                    context->analyzer->model,
                    context->expected_return_ast_type
                );

            const SemanticExpressionInfo* actual_info =
                semantic_model_get_expression_info(
                    context->analyzer->model,
                    value
                );

            if (expected_semantic_type &&
                actual_info &&
                actual_info->type &&
                (expected_semantic_type->kind ==
                     SEMANTIC_TYPE_POINTER ||
                 actual_info->type->kind ==
                     SEMANTIC_TYPE_POINTER)) {

                if (expected_semantic_type->kind !=
                        SEMANTIC_TYPE_POINTER ||
                    actual_info->type->kind !=
                        SEMANTIC_TYPE_POINTER ||
                    !semantic_types_match(
                        expected_semantic_type,
                        actual_info->type
                    )) {

                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Return pointer type mismatch.",
                        NULL
                    );

                    break;
                }
            }

            /*
             * Resolve integer literals using the function return type.
             */
            if (actual &&
                strcmp(actual, TYPE_INT_LITERAL) == 0 &&
                is_integer_type(expected)) {

                if (!semantic_model_record_expression(
                        context,
                        value,
                        expected
                    )) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Failed to resolve integer literal return type.",
                        NULL
                    );
                }
            }
            break;
        }

        case AST_STMT_EXPRESSION:
            analyze_expression(
                context,
                statement->expression_stmt.expression
            );
            break;

        case AST_STMT_UNSAFE:
            analyze_statement(
                context,
                statement->unsafe_stmt.body
            );
            break;

        case AST_STMT_MATCH: {
            const char* value_type = analyze_expression(
                context,
                statement->match_stmt.value
            );

            bool wildcard_seen = false;
            const AstEnum* enumeration =
                find_enum(context, value_type);

            for (const AstMatchArm* arm =
                     statement->match_stmt.arms;
                 arm;
                 arm = arm->next) {

                if (wildcard_seen) {
                    semantic_error(
                        context->analyzer,
                        statement->location,
                        "Wildcard arm must be unique and last.",
                        NULL
                    );
                }

                SemanticLocalScope arm_scope;
                scope_init(&arm_scope, context->scope);

                SemanticLocalScope* previous_scope = context->scope;
                context->scope = &arm_scope;

                SemanticScope* previous_model_scope =
                    context->model_scope;

                if (context->model_scope) {
                    SemanticScope* model_arm_scope =
                        semantic_model_create_scope(
                            context->analyzer->model,
                            context->model_scope,
                            NULL,
                            context->model_scope->function
                        );

                    if (!model_arm_scope) {
                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Failed to create match-arm scope in SemanticModel.",
                            NULL
                        );
                    } else {
                        model_arm_scope->owner_match_arm = arm;
                        context->model_scope = model_arm_scope;
                    }
                }

                if (arm->is_wildcard) {
                    wildcard_seen = true;
                } else {
                    const char* pattern_type =
                        analyze_expression(context, arm->pattern);

                    if (value_type && pattern_type &&
                        !types_compatible(value_type, pattern_type) &&
                        !types_compatible(pattern_type, value_type)) {
                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Match pattern type does not match value type.",
                            NULL
                        );
                    }

                    /* Detect duplicate enum variant patterns. */
                    if (enumeration &&
                        arm->pattern &&
                        arm->pattern->kind == AST_EXPR_MEMBER &&
                        arm->pattern->member.is_variant_access) {

                        const AstExpr* object =
                            arm->pattern->member.object;

                        if (object &&
                            object->kind == AST_EXPR_IDENTIFIER &&
                            object->identifier &&
                            strcmp(
                                object->identifier,
                                enumeration->name
                            ) == 0) {

                            for (const AstMatchArm* previous =
                                     statement->match_stmt.arms;
                                 previous != arm;
                                 previous = previous->next) {

                                if (!previous->is_wildcard &&
                                    previous->pattern &&
                                    previous->pattern->kind ==
                                        AST_EXPR_MEMBER &&
                                    previous->pattern->member.is_variant_access &&
                                    previous->pattern->member.member_name &&
                                    arm->pattern->member.member_name &&
                                    strcmp(
                                        previous->pattern->member.member_name,
                                        arm->pattern->member.member_name
                                    ) == 0) {

                                    semantic_error(
                                        context->analyzer,
                                        statement->location,
                                        "Duplicate enum variant in match.",
                                        NULL
                                    );
                                    break;
                                }
                            }
                        }
                    }
                }

                analyze_statement(context, arm->body);

                context->scope = previous_scope;
                context->model_scope = previous_model_scope;

                scope_destroy(&arm_scope);
            }

            /* Every enum variant must be covered unless '_' exists. */
            if (enumeration && !wildcard_seen) {
                for (const AstEnumVariant* variant =
                         enumeration->variants;
                     variant;
                     variant = variant->next) {

                    bool covered = false;

                    for (const AstMatchArm* arm =
                             statement->match_stmt.arms;
                         arm;
                         arm = arm->next) {

                        if (!arm->is_wildcard &&
                            arm->pattern &&
                            arm->pattern->kind == AST_EXPR_MEMBER &&
                            arm->pattern->member.is_variant_access &&
                            arm->pattern->member.member_name &&
                            variant->name &&
                            strcmp(
                                arm->pattern->member.member_name,
                                variant->name
                            ) == 0) {

                            covered = true;
                            break;
                        }
                    }

                    if (!covered) {
                        semantic_error(
                            context->analyzer,
                            statement->location,
                            "Non-exhaustive match: missing enum variant.",
                            NULL
                        );
                    }
                }
            }

            break;
        }

        default:
            break;
    }
}

/* =====================================================
   Return flow analysis
   ===================================================== */

static bool match_covers_enum(
    const SemanticContext* context,
    const AstStmt* statement
) {
    if (!statement ||
        statement->kind != AST_STMT_MATCH ||
        !statement->match_stmt.value) {
        return false;
    }

    const AstExpr* value = statement->match_stmt.value;

    if (value->kind != AST_EXPR_IDENTIFIER)
        return false;

    SemanticLocalSymbol* symbol = scope_find(
        context->scope,
        value->identifier
    );

    if (!symbol || !symbol->type_name)
        return false;

    const AstEnum* enumeration =
        find_enum(context, symbol->type_name);

    if (!enumeration)
        return false;

    for (const AstEnumVariant* variant = enumeration->variants;
         variant;
         variant = variant->next) {

        bool covered = false;

        for (const AstMatchArm* arm =
                 statement->match_stmt.arms;
             arm;
             arm = arm->next) {

            if (arm->is_wildcard) {
                covered = true;
                break;
            }

            if (arm->pattern &&
                arm->pattern->kind == AST_EXPR_MEMBER &&
                arm->pattern->member.is_variant_access &&
                arm->pattern->member.member_name &&
                variant->name &&
                strcmp(
                    arm->pattern->member.member_name,
                    variant->name
                ) == 0) {

                covered = true;
                break;
            }
        }

        if (!covered)
            return false;
    }

    return true;
}


static bool statement_guarantees_return(
    const SemanticContext* context,
    const AstStmt* statement
) {
    if (!statement)
        return false;

    switch (statement->kind) {
        case AST_STMT_RETURN:
            return true;

        case AST_STMT_BLOCK:
            for (const AstStmtList* item =
                     statement->block.statements;
                 item;
                 item = item->next) {

                if (statement_guarantees_return(
                        context, item->statement))
                    return true;
            }
            return false;

        case AST_STMT_IF:
            return
                statement->if_stmt.else_branch != NULL &&
                statement_guarantees_return(
                    context, statement->if_stmt.then_branch
                ) &&
                statement_guarantees_return(
                    context, statement->if_stmt.else_branch
                );

        case AST_STMT_UNSAFE:
            return statement_guarantees_return(
                context, statement->unsafe_stmt.body
            );

        case AST_STMT_MATCH: {
            const AstMatchArm* arm =
                statement->match_stmt.arms;

            if (!arm)
                return false;

            for (; arm; arm = arm->next) {
                if (!statement_guarantees_return(
                        context, arm->body))
                    return false;
            }

            if (match_covers_enum(context, statement))
                return true;

            for (const AstMatchArm* current =
                     statement->match_stmt.arms;
                 current;
                 current = current->next) {
                if (current->is_wildcard)
                    return true;
            }

            return false;
        }

        default:
            return false;
    }
}

/* =====================================================
   Function analysis
   ===================================================== */

static void analyze_function(
    SemanticContext* context,
    const AstFunction* function
) {
    SemanticLocalScope function_scope;
    scope_init(&function_scope, NULL);

    SemanticLocalScope* previous_scope = context->scope;
    const char* previous_return = context->expected_return_type;
    const AstType* previous_return_ast =
        context->expected_return_ast_type;
    bool previous_inside = context->inside_function;

    context->scope = &function_scope;

    SemanticFunction* model_function =
        semantic_model_find_function(
            context->analyzer->model,
            function->name
        );

    SemanticScope* previous_model_scope =
        context->model_scope;

    if (model_function && model_function->root_scope) {
        context->model_scope = model_function->root_scope;
    }

    context->expected_return_type =
        get_type_name(function->return_type);

    context->expected_return_ast_type =
        function->return_type;

    context->inside_function = true;

    for (const AstParameter* parameter = function->parameters;
         parameter;
         parameter = parameter->next) {
        if (!scope_define(
                context->scope,
                parameter->name,
                get_type_name(parameter->type),
                parameter->type,
                true)) {
            semantic_error(
                context->analyzer,
                function->location,
                "Duplicate parameter '%s'.",
                parameter->name
            );
        }
    }

    if (function->is_external) {

        for (const AstParameter* parameter =
                 function->parameters;
             parameter;
             parameter = parameter->next) {

            if (!is_c_abi_type(parameter->type, false)) {
                semantic_error(
                    context->analyzer,
                    function->location,
                    "External function parameter has an unsupported C ABI type.",
                    NULL
                );
            }
        }

        if (function->return_type &&
            !is_c_abi_type(function->return_type, true)) {
            semantic_error(
                context->analyzer,
                function->location,
                "External function has an unsupported C ABI return type.",
                NULL
            );
        }
    }

    if (!function->is_external) {

        analyze_statement(context, function->body);

        if (context->expected_return_type &&
            !statement_guarantees_return(
                context,
                function->body
            )) {

            semantic_error(
                context->analyzer,
                function->location,
                "Not all code paths return a value.",
                NULL
            );
        }
    }

    context->scope = previous_scope;
    context->model_scope = previous_model_scope;
    context->expected_return_type = previous_return;
    context->inside_function = previous_inside;
    context->expected_return_ast_type = previous_return_ast;

    scope_destroy(&function_scope);
}

/* =====================================================
   Public API
   ===================================================== */

void semantic_init(
    SemanticAnalyzer* analyzer,
    const AstProgram* program,
    FILE* output
) {
    if (!analyzer) {
        return;
    }

    analyzer->program = program;
    analyzer->output = output ? output : stderr;
    analyzer->error_count = 0;

    analyzer->model = semantic_model_new(program);

    if (!analyzer->model) {
        analyzer->error_count = 1;

        if (analyzer->output) {
            fputs(
                "[Semantic Error] Failed to create SemanticModel.\n",
                analyzer->output
            );
        }
    }
}

void semantic_destroy(
    SemanticAnalyzer* analyzer
) {
    if (!analyzer) {
        return;
    }

    semantic_model_free(analyzer->model);

    analyzer->model = NULL;
    analyzer->program = NULL;
    analyzer->output = NULL;
    analyzer->error_count = 0;
}

/* =====================================================
   SemanticModel built-in types
   ===================================================== */

static bool semantic_model_add_builtin_type(
    SemanticModel* model,
    const char* name,
    SemanticTypeKind kind,
    unsigned int bit_width,
    bool is_signed
) {
    if (!model || !name) {
        return false;
    }

    if (semantic_model_find_type(model, name)) {
        return true;
    }

    SemanticType* type = calloc(
        1,
        sizeof(SemanticType)
    );

    if (!type) {
        return false;
    }

    type->name = name;
    type->kind = kind;
    type->bit_width = bit_width;
    type->is_signed = is_signed;

    type->next = model->types;
    model->types = type;

    return true;
}

static bool semantic_model_register_builtin_types(
    SemanticModel* model
) {
    if (!model) {
        return false;
    }

    static const struct {
        const char* name;
        unsigned int bit_width;
        bool is_signed;
    } integer_types[] = {
        {"i8", 8, true},
        {"i16", 16, true},
        {"i32", 32, true},
        {"i64", 64, true},
        {"u8", 8, false},
        {"u16", 16, false},
        {"u32", 32, false},
        {"u64", 64, false}
    };

    for (size_t i = 0;
         i < sizeof(integer_types) / sizeof(integer_types[0]);
         i++) {

        if (!semantic_model_add_builtin_type(
                model,
                integer_types[i].name,
                SEMANTIC_TYPE_INTEGER,
                integer_types[i].bit_width,
                integer_types[i].is_signed
            )) {
            return false;
        }
    }

    if (!semantic_model_add_builtin_type(
            model, "f32",
            SEMANTIC_TYPE_FLOAT, 32, true
        ) ||
        !semantic_model_add_builtin_type(
            model, "f64",
            SEMANTIC_TYPE_FLOAT, 64, true
        ) ||
        !semantic_model_add_builtin_type(
            model, "bool",
            SEMANTIC_TYPE_BOOL, 1, false
        ) ||
        !semantic_model_add_builtin_type(
            model, "char",
            SEMANTIC_TYPE_CHAR, 32, false
        ) ||
        !semantic_model_add_builtin_type(
            model, "string",
            SEMANTIC_TYPE_STRING, 0, false
        ) ||
        !semantic_model_add_builtin_type(
            model, "void",
            SEMANTIC_TYPE_VOID, 0, false
        ) ||
        !semantic_model_add_builtin_type(
            model, "any",
            SEMANTIC_TYPE_UNKNOWN, 0, false
        ) ||
        !semantic_model_add_builtin_type(
            model, "<integer-literal>",
            SEMANTIC_TYPE_INTEGER_LITERAL, 0, true
        ) ||
        !semantic_model_add_builtin_type(
            model, "<float-literal>",
            SEMANTIC_TYPE_FLOAT_LITERAL, 0, true
        )) {
        return false;
    }

    return true;
}

/* =====================================================
   SemanticModel struct registration
   ===================================================== */

static bool semantic_model_register_struct(
    SemanticModel* model,
    const AstStruct* declaration
) {
    if (!model || !declaration || !declaration->name) {
        return false;
    }

    if (semantic_model_find_struct(
            model,
            declaration->name
        )) {
        return true;
    }

    if (semantic_model_find_type(
            model,
            declaration->name
        )) {
        return false;
    }

    SemanticType* type = calloc(
        1,
        sizeof(SemanticType)
    );

    SemanticStruct* structure = calloc(
        1,
        sizeof(SemanticStruct)
    );

    if (!type || !structure) {
        free(type);
        free(structure);
        return false;
    }

    type->kind = SEMANTIC_TYPE_STRUCT;
    type->name = declaration->name;
    type->structure_declaration = declaration;

    structure->declaration = declaration;
    structure->name = declaration->name;
    structure->type = type;

    SemanticField** field_tail = &structure->fields;

    size_t field_index = 0;

    for (
        const AstField* ast_field = declaration->fields;
        ast_field;
        ast_field = ast_field->next
    ) {
        SemanticField* field = calloc(
            1,
            sizeof(SemanticField)
        );

        if (!field) {
            free(type);

            while (structure->fields) {
                SemanticField* next =
                    structure->fields->next;

                free(structure->fields);
                structure->fields = next;
            }

            free(structure);
            return false;
        }

        field->declaration = ast_field;
        field->name = ast_field->name;
        field->index = field_index++;

        *field_tail = field;
        field_tail = &field->next;

        structure->field_count++;
    }

    type->next = model->types;
    model->types = type;

    structure->next = model->structures;
    model->structures = structure;

    return true;
}

static bool semantic_model_register_structs(
    SemanticModel* model,
    const AstProgram* program
) {
    if (!model || !program) {
        return false;
    }

    for (
        const AstUnit* unit = program->units;
        unit;
        unit = unit->next
    ) {
        for (
            const AstDecl* declaration = unit->declarations;
            declaration;
            declaration = declaration->next
        ) {
            if (declaration->kind != AST_DECL_STRUCT ||
                declaration->structure.generic_params != NULL) {
                continue;
            }

            if (!semantic_model_register_struct(
                    model,
                    &declaration->structure
                )) {
                return false;
            }
        }
    }

    return true;
}

/* =====================================================
   Semantic enum registration
   ===================================================== */

static bool semantic_model_register_enum(
    SemanticModel* model,
    const AstEnum* declaration
) {
    if (!model || !declaration || !declaration->name) {
        return false;
    }

    /*
     * Duplicate enum declarations are handled by
     * validate_enums(). Do not register them twice.
     */
    if (semantic_model_find_enum(
            model,
            declaration->name
        )) {
        return true;
    }

    /*
     * Reject collisions with built-in types or structs.
     */
    if (semantic_model_find_type(
            model,
            declaration->name
        )) {
        return false;
    }

    SemanticType* type = calloc(
        1,
        sizeof(SemanticType)
    );

    SemanticEnum* enumeration = calloc(
        1,
        sizeof(SemanticEnum)
    );

    if (!type || !enumeration) {
        free(type);
        free(enumeration);
        return false;
    }

    type->kind = SEMANTIC_TYPE_ENUM;
    type->name = declaration->name;
    type->enum_declaration = declaration;

    enumeration->declaration = declaration;
    enumeration->name = declaration->name;
    enumeration->type = type;

    SemanticEnumVariant** variant_tail =
        &enumeration->variants;

    size_t variant_index = 0;

    for (
        const AstEnumVariant* source_variant =
            declaration->variants;
        source_variant;
        source_variant = source_variant->next
    ) {
        SemanticEnumVariant* variant = calloc(
            1,
            sizeof(SemanticEnumVariant)
        );

        if (!variant) {
            free(type);

            SemanticEnumVariant* current_variant =
                enumeration->variants;

            while (current_variant) {
                SemanticEnumVariant* next_variant =
                    current_variant->next;

                free(current_variant->payload_types);
                free(current_variant);

                current_variant = next_variant;
            }

            free(enumeration);
            return false;
        }

        variant->declaration = source_variant;
        variant->name = source_variant->name;
        variant->index = variant_index;
        variant->payload_count =
            source_variant->payload_count;

        if (variant->payload_count > 0) {
            variant->payload_types = calloc(
                variant->payload_count,
                sizeof(SemanticType*)
            );

            if (!variant->payload_types) {
                free(variant);
                free(type);

            SemanticEnumVariant* current_variant =
                enumeration->variants;

            while (current_variant) {
                SemanticEnumVariant* next_variant =
                    current_variant->next;

                free(current_variant->payload_types);
                free(current_variant);

                current_variant = next_variant;
            }

                free(enumeration);
                return false;
            }
        }

        *variant_tail = variant;
        variant_tail = &variant->next;

        enumeration->variant_count++;
        variant_index++;
    }

    /*
     * Publish the completed records only after
     * all allocations have succeeded.
     */
    type->next = model->types;
    model->types = type;

    enumeration->next = model->enumerations;
    model->enumerations = enumeration;

    return true;
}

static bool semantic_model_register_enums(
    SemanticModel* model,
    const AstProgram* program
) {
    if (!model || !program) {
        return false;
    }

    for (
        const AstUnit* unit = program->units;
        unit;
        unit = unit->next
    ) {
        for (
            const AstDecl* declaration = unit->declarations;
            declaration;
            declaration = declaration->next
        ) {
            if (declaration->kind != AST_DECL_ENUM) {
                continue;
            }

            if (!semantic_model_register_enum(
                    model,
                    &declaration->enumeration
                )) {
                return false;
            }
        }
    }

    return true;
}

/* =====================================================
   AST type resolution
   ===================================================== */

static SemanticTypeInfo* semantic_model_find_type_info(
    SemanticModel* model,
    const AstType* source_type
) {
    for (
        SemanticTypeInfo* info = model->type_infos;
        info;
        info = info->next
    ) {
        if (info->source_type == source_type) {
            return info;
        }
    }

    return NULL;
}

static void semantic_model_append_type(
    SemanticModel* model,
    SemanticType* type
) {
    if (!model || !type)
        return;

    type->next = model->types;
    model->types = type;
}

static SemanticType* semantic_model_resolve_ast_type(
    SemanticModel* model,
    const AstType* source_type
) {
    if (!model || !source_type)
        return NULL;

    SemanticTypeInfo* existing =
        semantic_model_find_type_info(
            model,
            source_type
        );

    if (existing) {
        return existing->resolved_type;
    }

    SemanticType* resolved = NULL;

    switch (source_type->kind) {
        case AST_TYPE_NAMED:
            resolved = semantic_model_find_type(
                model,
                source_type->name
            );
            break;

        case AST_TYPE_POINTER:
        case AST_TYPE_ARRAY: {
            if (!source_type->element_type)
                return NULL;

            SemanticType* element_type =
                semantic_model_resolve_ast_type(
                    model,
                    source_type->element_type
                );

            if (!element_type)
                return NULL;

            resolved = calloc(1, sizeof(SemanticType));

            if (!resolved)
                return NULL;

            resolved->kind =
                source_type->kind == AST_TYPE_POINTER
                    ? SEMANTIC_TYPE_POINTER
                    : SEMANTIC_TYPE_ARRAY;

            resolved->source_type = source_type;
            resolved->element_type = element_type;
            resolved->array_size = source_type->array_size;

            semantic_model_append_type(model, resolved);
            break;
        }

        case AST_TYPE_GENERIC: {
            if (!source_type->name)
                return NULL;

            SemanticType* base_type =
                semantic_model_find_type(
                    model,
                    source_type->name
                );

            if (!base_type)
                return NULL;

            resolved = calloc(1, sizeof(SemanticType));

            if (!resolved)
                return NULL;

            resolved->kind = base_type->kind;
            resolved->name = base_type->name;
            resolved->source_type = source_type;

            resolved->bit_width = base_type->bit_width;
            resolved->is_signed = base_type->is_signed;

            resolved->structure_declaration =
                base_type->structure_declaration;

            resolved->enum_declaration =
                base_type->enum_declaration;

            resolved->generic_count =
                source_type->generic_count;

            if (resolved->generic_count > 0) {
                resolved->generic_args = calloc(
                    resolved->generic_count,
                    sizeof(SemanticType*)
                );

                if (!resolved->generic_args) {
                    free(resolved);
                    return NULL;
                }

                for (
                    size_t i = 0;
                    i < resolved->generic_count;
                    i++
                ) {
                    resolved->generic_args[i] =
                        semantic_model_resolve_ast_type(
                            model,
                            source_type->generic_args[i]
                        );

                    if (!resolved->generic_args[i]) {
                        free(resolved->generic_args);
                        free(resolved);
                        return NULL;
                    }
                }
            }

            semantic_model_append_type(model, resolved);
            break;
        }

        default:
            return NULL;
    }

    if (!resolved)
        return NULL;

    SemanticTypeInfo* info =
        calloc(1, sizeof(SemanticTypeInfo));

    if (!info)
        return NULL;

    info->source_type = source_type;
    info->resolved_type = resolved;

    info->next = model->type_infos;
    model->type_infos = info;

    return resolved;
}

/* =====================================================
   Populate declared type references
   ===================================================== */

static SemanticType* semantic_model_resolve_inferred_type(
    SemanticModel* model,
    const AstType* source_type
) {
    if (!model || !source_type) {
        return NULL;
    }

    if (source_type->kind == AST_TYPE_NAMED) {
        return semantic_model_find_type(
            model,
            source_type->name
        );
    }

    SemanticType* type = calloc(
        1,
        sizeof(SemanticType)
    );

    if (!type) {
        return NULL;
    }

    if (source_type->kind == AST_TYPE_POINTER ||
        source_type->kind == AST_TYPE_ARRAY) {

        type->kind =
            source_type->kind == AST_TYPE_POINTER
                ? SEMANTIC_TYPE_POINTER
                : SEMANTIC_TYPE_ARRAY;

        type->element_type =
            semantic_model_resolve_inferred_type(
                model,
                source_type->element_type
            );

        if (!type->element_type) {
            free(type);
            return NULL;
        }

        type->array_size = source_type->array_size;

    } else if (source_type->kind == AST_TYPE_GENERIC) {

        SemanticType* base =
            semantic_model_find_type(
                model,
                source_type->name
            );

        if (!base) {
            free(type);
            return NULL;
        }

        type->kind = base->kind;
        type->name = base->name;
        type->bit_width = base->bit_width;
        type->is_signed = base->is_signed;
        type->structure_declaration =
            base->structure_declaration;
        type->enum_declaration =
            base->enum_declaration;

        type->generic_count = source_type->generic_count;

        if (type->generic_count > 0) {
            type->generic_args = calloc(
                type->generic_count,
                sizeof(SemanticType*)
            );

            if (!type->generic_args) {
                free(type);
                return NULL;
            }

            for (size_t i = 0;
                 i < type->generic_count;
                 i++) {

                type->generic_args[i] =
                    semantic_model_resolve_inferred_type(
                        model,
                        source_type->generic_args[i]
                    );

                if (!type->generic_args[i]) {
                    free(type->generic_args);
                    free(type);
                    return NULL;
                }
            }
        }

    } else {
        free(type);
        return NULL;
    }

    semantic_model_append_type(
        model,
        type
    );

    return type;
}

static bool semantic_model_resolve_declared_types(
    SemanticModel* model,
    const AstProgram* program
) {
    if (!model || !program)
        return false;

    for (
        const AstUnit* unit = program->units;
        unit;
        unit = unit->next
    ) {
        for (
            const AstDecl* declaration = unit->declarations;
            declaration;
            declaration = declaration->next
        ) {
            if (declaration->kind == AST_DECL_STRUCT) {
                if (declaration->structure.generic_params != NULL) 
                    continue;

                const AstStruct* source =
                    &declaration->structure;

                SemanticStruct* structure =
                    semantic_model_find_struct(
                        model,
                        source->name
                    );

                if (!structure)
                    return false;

                for (
                    const AstField* field = source->fields;
                    field;
                    field = field->next
                ) {
                    SemanticField* semantic_field =
                        structure->fields;

                    while (
                        semantic_field &&
                        semantic_field->declaration != field
                    ) {
                        semantic_field = semantic_field->next;
                    }

                    if (!semantic_field)
                        return false;

                    semantic_field->type =
                        semantic_model_resolve_ast_type(
                            model,
                            field->type
                        );

                    if (!semantic_field->type)
                        return false;
                }
            }

            if (declaration->kind == AST_DECL_ENUM) {
                const AstEnum* source =
                    &declaration->enumeration;

                SemanticEnum* enumeration =
                    semantic_model_find_enum(
                        model,
                        source->name
                    );

                if (!enumeration)
                    return false;

                for (
                    const AstEnumVariant* variant =
                        source->variants;
                    variant;
                    variant = variant->next
                ) {
                    SemanticEnumVariant* semantic_variant =
                        enumeration->variants;

                    while (
                        semantic_variant &&
                        semantic_variant->declaration != variant
                    ) {
                        semantic_variant = semantic_variant->next;
                    }

                    if (!semantic_variant)
                        return false;

                    for (
                        size_t i = 0;
                        i < variant->payload_count;
                        i++
                    ) {
                        semantic_variant->payload_types[i] =
                            semantic_model_resolve_ast_type(
                                model,
                                variant->payload_types[i]
                            );

                        if (!semantic_variant->payload_types[i])
                            return false;
                    }
                }
            }

            if (declaration->kind == AST_DECL_FUNCTION) {
                if (declaration->function.generic_params != NULL) 
                    continue;

                const AstFunction* function =
                    &declaration->function;

                for (
                    const AstParameter* parameter =
                        function->parameters;
                    parameter;
                    parameter = parameter->next
                ) {
                    if (!semantic_model_resolve_ast_type(
                            model,
                            parameter->type
                        )) {
                        return false;
                    }
                }

                if (
                    function->return_type &&
                    !semantic_model_resolve_ast_type(
                        model,
                        function->return_type
                    )
                ) {
                    return false;
                }
            }
        }
    }

    return true;
}

/* =====================================================
   Function registration
   ===================================================== */

static bool semantic_model_register_functions(
    SemanticModel* model,
    const AstProgram* program
) {
    if (!model || !program)
        return false;

    for (
        const AstUnit* unit = program->units;
        unit;
        unit = unit->next
    ) {
        for (
            const AstDecl* declaration = unit->declarations;
            declaration;
            declaration = declaration->next
        ) {
            if (declaration->kind != AST_DECL_FUNCTION ||
                declaration->function.generic_params != NULL)
                continue;

            const AstFunction* source =
                &declaration->function;

            if (!source->name)
                return false;

            SemanticFunction* function =
                calloc(1, sizeof(SemanticFunction));

            if (!function)
                return false;

            function->declaration = source;
            function->unit = unit;
            function->name = source->name;

            function->return_type =
                source->return_type
                    ? semantic_model_resolve_ast_type(
                        model,
                        source->return_type
                    )
                    : semantic_model_find_type(
                        model,
                        "void"
                    );

            if (!function->return_type) {
                free(function);
                return false;
            }

            function->root_scope =
                calloc(1, sizeof(SemanticScope));

            if (!function->root_scope) {
                free(function);
                return false;
            }

            function->root_scope->function = function;
            function->root_scope->parent = model->global_scope;

            SemanticScope** scope_tail =
                &model->global_scope->first_child;

            while (*scope_tail) {
                scope_tail = &(*scope_tail)->next_sibling;
            }

            *scope_tail = function->root_scope;

            SemanticParameter** parameter_tail =
                &function->parameters;

            SemanticSymbol** symbol_tail =
                &function->root_scope->symbols;

            for (
                const AstParameter* parameter =
                    source->parameters;
                parameter;
                parameter = parameter->next
            ) {
                if (!parameter->name || !parameter->type)
                    return false;

                SemanticType* parameter_type =
                    semantic_model_resolve_ast_type(
                        model,
                        parameter->type
                    );

                if (!parameter_type)
                    return false;

                SemanticParameter* semantic_parameter =
                    calloc(1, sizeof(SemanticParameter));

                if (!semantic_parameter)
                    return false;

                SemanticSymbol* symbol =
                    calloc(1, sizeof(SemanticSymbol));

                if (!symbol) {
                    free(semantic_parameter);
                    return false;
                }

                symbol->kind = SEMANTIC_SYMBOL_PARAMETER;
                symbol->name = parameter->name;
                symbol->type = parameter_type;
                symbol->is_mutable = false;
                symbol->parameter_declaration = parameter;
                symbol->scope = function->root_scope;

                semantic_parameter->declaration = parameter;
                semantic_parameter->symbol = symbol;
                semantic_parameter->type = parameter_type;

                *parameter_tail = semantic_parameter;
                parameter_tail = &semantic_parameter->next;

                *symbol_tail = symbol;
                symbol_tail = &symbol->next;

                function->parameter_count++;
            }

            SemanticFunction** function_tail =
                &model->functions;

            while (*function_tail) {
                function_tail = &(*function_tail)->next;
            }

            *function_tail = function;
        }
    }

    return true;
}

bool semantic_analyze(SemanticAnalyzer* analyzer) {
    if (!analyzer ||
        !analyzer->program ||
        !analyzer->model) {
        return false;
    }
 
    SemanticContext context = {0};
    context.analyzer = analyzer;

    if (!semantic_model_register_builtin_types(
            analyzer->model
        )) {
        semantic_error(
            analyzer,
            (AstLocation){0},
            "Failed to register built-in semantic types.",
            NULL
        );

        return false;
    }

    if (!semantic_model_register_structs(
            analyzer->model,
            analyzer->program
        )) {
        semantic_error(
            analyzer,
            (AstLocation){0},
            "Failed to register semantic struct types.",
            NULL
        );

        return false;
    }

    if (!semantic_model_register_enums(
            analyzer->model,
            analyzer->program
        )) {
        semantic_error(
            analyzer,
            (AstLocation){0},
            "Failed to register semantic enum types.",
            NULL
        );

        return false;
    }

    /* Validate enum declarations before analyzing expressions. */
    validate_structs(&context);
    validate_enums(&context);
    validate_declared_types(&context);

    if (analyzer->error_count == 0) {
        if (!semantic_model_resolve_declared_types(
                analyzer->model,
                analyzer->program
            )) {
            semantic_error(
                analyzer,
                (AstLocation){0},
                "Failed to resolve declared types in SemanticModel.",
                NULL
            );
        }
    }

    if (analyzer->error_count == 0) {
        if (!semantic_model_register_functions(
                analyzer->model,
                analyzer->program
            )) {
            semantic_error(
                analyzer,
                (AstLocation){0},
                "Failed to register functions in SemanticModel.",
                NULL
            );
        }
    }

    /* Register functions before analyzing their bodies. */

    for (const AstUnit* unit = analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind == AST_DECL_FUNCTION &&
                declaration->function.generic_params == NULL) {
                register_function(
                    &context,
                    &declaration->function
                );
            }
        }
    }

    /* Analyze function bodies. */

    for (const AstUnit* unit = analyzer->program->units;
         unit;
         unit = unit->next) {
        for (const AstDecl* declaration = unit->declarations;
             declaration;
             declaration = declaration->next) {
            if (declaration->kind == AST_DECL_FUNCTION &&
                declaration->function.generic_params == NULL) {
                analyze_function(
                    &context,
                    &declaration->function
                );
            }
        }
    }

    free_functions(context.functions);

    if (analyzer->error_count == 0 && analyzer->output) {
        fputs("Semantic analysis successful.\n", analyzer->output);
    }

    return analyzer->error_count == 0;
}

size_t semantic_error_count(
    const SemanticAnalyzer* analyzer
) {
    return analyzer ? analyzer->error_count : 0;
}
