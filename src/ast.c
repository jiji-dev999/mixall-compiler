
#include "ast.h"

#include <stdlib.h>
#include <stdio.h>

/* =====================================================
   Type cleanup
   ===================================================== */

void ast_type_free(AstType* type) {
    while (type != NULL) {
        AstType* next = type->next;

        free(type->name);

        ast_type_free(type->element_type);

        for (size_t i = 0; i < type->generic_count; i++) {
            ast_type_free(type->generic_args[i]);
        }

        free(type->generic_args);
        free(type);

        type = next;
    }
}

/* =====================================================
   Expression cleanup
   ===================================================== */

void ast_expr_free(AstExpr* expression) {
    if (expression == NULL) return;

    switch (expression->kind) {
        case AST_EXPR_STRING:
            free(expression->string_value);
            break;

        case AST_EXPR_IDENTIFIER:
            free(expression->identifier);
            break;

        case AST_EXPR_BINARY:
        case AST_EXPR_ASSIGN:
            ast_expr_free(expression->binary.left);
            ast_expr_free(expression->binary.right);
            break;

        case AST_EXPR_UNARY:
            ast_expr_free(expression->unary.operand);
            break;

        case AST_EXPR_CALL:
            ast_expr_free(expression->call.callee);

            for (size_t i = 0;
                 i < expression->call.argument_count;
                 i++) {
                ast_expr_free(expression->call.arguments[i]);
            }

            free(expression->call.arguments);

            for (size_t i = 0; i < expression->call.generic_count; i++) {
                ast_type_free(expression->call.generic_args[i]);
            }

            free(expression->call.generic_args);

            break;

        case AST_EXPR_MEMBER:
            ast_expr_free(expression->member.object);
            free(expression->member.member_name);
            break;

        case AST_EXPR_INDEX:
            ast_expr_free(expression->index.object);
            ast_expr_free(expression->index.index);
            break;

        case AST_EXPR_RANGE:
            ast_expr_free(expression->range.start);
            ast_expr_free(expression->range.end);
            break;

        case AST_EXPR_ARRAY:
            for (size_t i = 0;
                 i < expression->array.element_count;
                 i++) {
                ast_expr_free(expression->array.elements[i]);
            }

            free(expression->array.elements);
            break;

        case AST_EXPR_CAST:
            ast_expr_free(expression->cast.expression);
            ast_type_free(expression->cast.target_type);
            break;

        case AST_EXPR_TYPE_INTRINSIC:
            ast_type_free(expression->type_intrinsic.target_type);
            break;

        case AST_EXPR_STRUCT_INIT: {
            free(expression->struct_init.type_name);

            AstStructInitField* field =
                expression->struct_init.fields;

            while (field) {
                AstStructInitField* next = field->next;

                free(field->name);
                ast_expr_free(field->value);
                free(field);

                field = next;
            }

            for (size_t i = 0; i < expression->struct_init.generic_count; i++) {
                ast_type_free(expression->struct_init.generic_args[i]);
            }

            free(expression->struct_init.generic_args);

            break;
        }

        case AST_EXPR_INTEGER:
        case AST_EXPR_FLOAT:
        case AST_EXPR_BOOLEAN:
        case AST_EXPR_CHAR:
            break;
    }

    free(expression);
}

/* =====================================================
   Statement list cleanup
   ===================================================== */

static void ast_stmt_list_free(AstStmtList* list) {
    while (list != NULL) {
        AstStmtList* next = list->next;

        ast_stmt_free(list->statement);
        free(list);

        list = next;
    }
}

/* =====================================================
   Match arms cleanup
   ===================================================== */

static void ast_match_arms_free(AstMatchArm* arm) {
    while (arm != NULL) {
        AstMatchArm* next = arm->next;

        ast_expr_free(arm->pattern);
        ast_stmt_free(arm->body);

        free(arm);
        arm = next;
    }
}

/* =====================================================
   Statement cleanup
   ===================================================== */

void ast_stmt_free(AstStmt* statement) {
    if (statement == NULL) return;

    switch (statement->kind) {
        case AST_STMT_BLOCK:
            ast_stmt_list_free(statement->block.statements);
            break;

        case AST_STMT_LET:
        case AST_STMT_CONST:
            free(statement->variable.name);
            ast_type_free(statement->variable.type);
            ast_expr_free(statement->variable.initializer);
            break;

        case AST_STMT_IF:
            ast_expr_free(statement->if_stmt.condition);
            ast_stmt_free(statement->if_stmt.then_branch);
            ast_stmt_free(statement->if_stmt.else_branch);
            break;

        case AST_STMT_WHILE:
            ast_expr_free(statement->while_stmt.condition);
            ast_stmt_free(statement->while_stmt.body);
            break;

        case AST_STMT_FOR:
            free(statement->for_stmt.variable);
            ast_expr_free(statement->for_stmt.iterable);
            ast_stmt_free(statement->for_stmt.body);
            break;

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            break;

        case AST_STMT_RETURN:
            ast_expr_free(statement->return_stmt.value);
            break;

        case AST_STMT_EXPRESSION:
            ast_expr_free(statement->expression_stmt.expression);
            break;

        case AST_STMT_UNSAFE:
            ast_stmt_free(statement->unsafe_stmt.body);
            break;

        case AST_STMT_MATCH:
            ast_expr_free(statement->match_stmt.value);
            ast_match_arms_free(statement->match_stmt.arms);
            break;
    }

    free(statement);
}

/* =====================================================
   Declaration cleanup
   ===================================================== */

static void ast_parameters_free(AstParameter* parameter) {
    while (parameter != NULL) {
        AstParameter* next = parameter->next;

        free(parameter->name);
        ast_type_free(parameter->type);

        free(parameter);
        parameter = next;
    }
}

static void ast_fields_free(AstField* field) {
    while (field != NULL) {
        AstField* next = field->next;

        free(field->name);
        ast_type_free(field->type);

        free(field);
        field = next;
    }
}

static void ast_enum_variants_free(AstEnumVariant* variant) {
    while (variant != NULL) {
        AstEnumVariant* next = variant->next;

        free(variant->name);

        for (size_t i = 0; i < variant->payload_count; i++) {
            ast_type_free(variant->payload_types[i]);
        }

        free(variant->payload_types);
        free(variant);

        variant = next;
    }
}

void ast_type_params_free(AstTypeParam* params) {
    while (params != NULL) {
        AstTypeParam* next = params->next;
        free(params->name);
        free(params);
        params = next;
    }
}

void ast_decl_free(AstDecl* declaration) {
    while (declaration != NULL) {
        AstDecl* next = declaration->next;

        switch (declaration->kind) {
            case AST_DECL_FUNCTION:
                free(declaration->function.name);
                free(declaration->function.abi_name);
                ast_parameters_free(
                    declaration->function.parameters
                );
                ast_type_free(declaration->function.return_type);
                ast_type_params_free(declaration->function.generic_params);
                ast_stmt_free(declaration->function.body);
                break;

            case AST_DECL_STRUCT:
                free(declaration->structure.name);
                ast_fields_free(declaration->structure.fields);
                ast_type_params_free(declaration->structure.generic_params);
                break;

            case AST_DECL_ENUM:
                free(declaration->enumeration.name);
                ast_enum_variants_free(
                    declaration->enumeration.variants
                );
                break;

            case AST_DECL_BIND:
                free(declaration->bind.unit_name);
                free(declaration->bind.symbol_name);
                free(declaration->bind.alias);
                break;
        }

        free(declaration);
        declaration = next;
    }
}

/* =====================================================
   Unit cleanup
   ===================================================== */

void ast_unit_free(AstUnit* unit) {
    while (unit != NULL) {
        AstUnit* next = unit->next;

        free(unit->name);
        ast_decl_free(unit->declarations);

        free(unit);
        unit = next;
    }
}

/* =====================================================
   Program lifecycle
   ===================================================== */

AstProgram* ast_program_new(void) {
    return calloc(1, sizeof(AstProgram));
}

void ast_program_free(AstProgram* program) {
    if (program == NULL) return;

    ast_unit_free(program->units);
    free(program);
}
