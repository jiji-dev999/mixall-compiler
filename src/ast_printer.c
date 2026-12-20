
#include "ast_printer.h"

#include <stdio.h>

/* =====================================================
   Helpers
   ===================================================== */

static void print_indent(FILE* out, int depth) {
    for (int i = 0; i < depth; i++) {
        fputs("    ", out);
    }
}

static const char* target_name(AstTarget target) {
    switch (target) {
        case AST_TARGET_NATIVE: return "native";
        case AST_TARGET_JVM: return "jvm";
        case AST_TARGET_DOTNET: return "dotnet";
        case AST_TARGET_PYTHON: return "python";
        case AST_TARGET_WASM: return "wasm";
        default: return "unspecified";
    }
}

static const char* memory_name(AstMemoryMode mode) {
    switch (mode) {
        case AST_MEMORY_GC: return "gc";
        case AST_MEMORY_OWNERSHIP: return "ownership";
        case AST_MEMORY_NO_GC: return "no_gc";
        default: return "unspecified";
    }
}

static const char* type_mode_name(AstTypeMode mode) {
    switch (mode) {
        case AST_TYPES_STATIC: return "static_types";
        case AST_TYPES_DYNAMIC: return "dynamic_types";
        default: return "unspecified";
    }
}

static const char* operator_name(AstOperator op) {
    switch (op) {
        case AST_OP_ADD: return "+";
        case AST_OP_SUB: return "-";
        case AST_OP_MUL: return "*";
        case AST_OP_DIV: return "/";
        case AST_OP_MOD: return "%";
        case AST_OP_EQUAL: return "==";
        case AST_OP_NOT_EQUAL: return "!=";
        case AST_OP_LESS: return "<";
        case AST_OP_LESS_EQUAL: return "<=";
        case AST_OP_GREATER: return ">";
        case AST_OP_GREATER_EQUAL: return ">=";
        case AST_OP_LOGICAL_AND: return "&&";
        case AST_OP_LOGICAL_OR: return "||";
        case AST_OP_BIT_AND: return "&";
        case AST_OP_BIT_OR: return "|";
        case AST_OP_NEGATE: return "-";
        case AST_OP_NOT: return "!";
        case AST_OP_ASSIGN: return "=";
        case AST_OP_ADD_ASSIGN: return "+=";
        case AST_OP_SUB_ASSIGN: return "-=";
        case AST_OP_MUL_ASSIGN: return "*=";
        case AST_OP_DIV_ASSIGN: return "/=";
        default: return "?";
    }
}

/* =====================================================
   Type printer
   ===================================================== */

static void print_type(const AstType* type, FILE* out) {
    if (!type) {
        fputs("void", out);
        return;
    }

    switch (type->kind) {
        case AST_TYPE_NAMED:
            fputs(type->name ? type->name : "<unnamed>", out);
            break;

        case AST_TYPE_POINTER:
            fputs("*", out);
            print_type(type->element_type, out);
            break;

        case AST_TYPE_ARRAY:
            fputc('[', out);
            print_type(type->element_type, out);
            fprintf(out, "; %zu]", type->array_size);
            break;

        case AST_TYPE_GENERIC:
            fputs(type->name ? type->name : "<generic>", out);
            fputc('<', out);

            for (size_t i = 0; i < type->generic_count; i++) {
                if (i > 0) {
                    fputs(", ", out);
                }
                print_type(type->generic_args[i], out);
            }

            fputc('>', out);
            break;

        default:
            fputs("<unknown-type>", out);
            break;
    }
}

/* =====================================================
   Expression printer
   ===================================================== */

static void print_expression(const AstExpr* expr, FILE* out);

static void print_char_value(char value, FILE* out) {
    fputc('\'', out);

    switch (value) {
        case '\n':
            fputs("\\n", out);
            break;

        case '\r':
            fputs("\\r", out);
            break;

        case '\t':
            fputs("\\t", out);
            break;

        case '\0':
            fputs("\\0", out);
            break;

        case '\\':
            fputs("\\\\", out);
            break;

        case '\'':
            fputs("\\'", out);
            break;

        case '"':
            fputs("\\\"", out);
            break;

        default:
            fputc(value, out);
            break;
    }

    fputc('\'', out);
}

static void print_expression_list(
    AstExpr** expressions,
    size_t count,
    FILE* out
) {
    for (size_t i = 0; i < count; i++) {
        if (i > 0) {
            fputs(", ", out);
        }
        print_expression(expressions[i], out);
    }
}

static void print_expression(const AstExpr* expr, FILE* out) {
    if (!expr) {
        fputs("<null-expression>", out);
        return;
    }

    switch (expr->kind) {
        case AST_EXPR_INTEGER:
            fprintf(out, "%lld", expr->integer_value);
            break;

        case AST_EXPR_FLOAT:
            fprintf(out, "%g", expr->float_value);
            break;

        case AST_EXPR_STRING:
            fprintf(out, "\"%s\"", expr->string_value
                ? expr->string_value : "");
            break;

        case AST_EXPR_CHAR:
            print_char_value(expr->char_value, out);
            break;

        case AST_EXPR_BOOLEAN:
            fputs(expr->boolean_value ? "true" : "false", out);
            break;

        case AST_EXPR_IDENTIFIER:
            fputs(expr->identifier ? expr->identifier : "<identifier>", out);
            break;

        case AST_EXPR_BINARY:
            fputc('(', out);
            print_expression(expr->binary.left, out);
            fprintf(out, " %s ", operator_name(expr->binary.op));
            print_expression(expr->binary.right, out);
            fputc(')', out);
            break;

        case AST_EXPR_ASSIGN:
            fputc('(', out);
            print_expression(expr->binary.left, out);
            fprintf(out, " %s ", operator_name(expr->binary.op));
            print_expression(expr->binary.right, out);
            fputc(')', out);
            break;

        case AST_EXPR_UNARY:
            fprintf(out, "%s", operator_name(expr->unary.op));
            print_expression(expr->unary.operand, out);
            break;

        case AST_EXPR_CALL:
            print_expression(expr->call.callee, out);
            fputc('(', out);
            print_expression_list(
                expr->call.arguments,
                expr->call.argument_count,
                out
            );
            fputc(')', out);
            break;

        case AST_EXPR_STRUCT_INIT: {
            fprintf(
                out,
                "%s { ",
                expr->struct_init.type_name
                    ? expr->struct_init.type_name
                    : "<struct>"
            );

            const AstStructInitField* field =
                expr->struct_init.fields;

            while (field) {
                fprintf(
                    out,
                    "%s: ",
                    field->name ? field->name : "<field>"
                );

                print_expression(field->value, out);

                if (field->next)
                    fputs(", ", out);

                field = field->next;
            }

            fputs(" }", out);
            break;
        }

        case AST_EXPR_MEMBER:
            print_expression(expr->member.object, out);
            fputs(
                expr->member.is_variant_access ? "::" : ".",
                out
            );
            fputs(
                expr->member.member_name
                    ? expr->member.member_name
                    : "<member>",
                out
            );
            break;

        case AST_EXPR_INDEX:
            print_expression(expr->index.object, out);
            fputc('[', out);
            print_expression(expr->index.index, out);
            fputc(']', out);
            break;

        case AST_EXPR_ARRAY:
            fputc('[', out);
            print_expression_list(
                expr->array.elements,
                expr->array.element_count,
                out
            );
            fputc(']', out);
            break;

        default:
            fputs("<unknown-expression>", out);
            break;
    }
}

/* =====================================================
   Statement printer
   ===================================================== */

static void print_statement(
    const AstStmt* statement,
    FILE* out,
    int depth
);

static void print_statement_list(
    const AstStmtList* list,
    FILE* out,
    int depth
) {
    while (list) {
        print_statement(list->statement, out, depth);
        list = list->next;
    }
}

static void print_statement(
    const AstStmt* statement,
    FILE* out,
    int depth
) {
    if (!statement) {
        print_indent(out, depth);
        fputs("<null-statement>\n", out);
        return;
    }

    switch (statement->kind) {
        case AST_STMT_BLOCK:
            print_indent(out, depth);
            fputs("{\n", out);
            print_statement_list(
                statement->block.statements,
                out,
                depth + 1
            );
            print_indent(out, depth);
            fputs("}\n", out);
            break;

        case AST_STMT_LET:
        case AST_STMT_CONST:
            print_indent(out, depth);
            fputs(
                statement->kind == AST_STMT_LET ? "let " : "const ",
                out
            );
            fputs(
                statement->variable.name
                    ? statement->variable.name
                    : "<variable>",
                out
            );

            if (statement->variable.type) {
                fputs(": ", out);
                print_type(statement->variable.type, out);
            }

            if (statement->variable.initializer) {
                fputs(" = ", out);
                print_expression(statement->variable.initializer, out);
            }

            fputs(";\n", out);
            break;

        case AST_STMT_IF:
            print_indent(out, depth);
            fputs("if ", out);
            print_expression(statement->if_stmt.condition, out);
            fputs("\n", out);

            print_statement(
                statement->if_stmt.then_branch,
                out,
                depth
            );

            if (statement->if_stmt.else_branch) {
                print_indent(out, depth);
                fputs("else\n", out);
                print_statement(
                    statement->if_stmt.else_branch,
                    out,
                    depth
                );
            }
            break;

        case AST_STMT_WHILE:
            print_indent(out, depth);
            fputs("while ", out);
            print_expression(statement->while_stmt.condition, out);
            fputs("\n", out);
            print_statement(
                statement->while_stmt.body,
                out,
                depth
            );
            break;

        case AST_STMT_FOR:
            print_indent(out, depth);
            fprintf(
                out,
                "for %s in ",
                statement->for_stmt.variable
                    ? statement->for_stmt.variable
                    : "<variable>"
            );
            print_expression(statement->for_stmt.iterable, out);
            fputs("\n", out);
            print_statement(
                statement->for_stmt.body,
                out,
                depth
            );
            break;

        case AST_STMT_RETURN:
            print_indent(out, depth);
            fputs("return", out);

            if (statement->return_stmt.value) {
                fputc(' ', out);
                print_expression(statement->return_stmt.value, out);
            }

            fputs(";\n", out);
            break;

        case AST_STMT_EXPRESSION:
            print_indent(out, depth);
            print_expression(
                statement->expression_stmt.expression,
                out
            );
            fputs(";\n", out);
            break;

        case AST_STMT_UNSAFE:
            print_indent(out, depth);
            fputs("unsafe\n", out);
            print_statement(
                statement->unsafe_stmt.body,
                out,
                depth
            );
            break;

        case AST_STMT_MATCH: {
            print_indent(out, depth);
            fputs("match ", out);
            print_expression(statement->match_stmt.value, out);
            fputs(" {\n", out);

            const AstMatchArm* arm = statement->match_stmt.arms;

            while (arm) {
                print_indent(out, depth + 1);

                if (arm->is_wildcard) {
                    fputs("_", out);
                } else {
                    print_expression(arm->pattern, out);
                }

                fputs(" =>\n", out);
                print_statement(arm->body, out, depth + 2);

                arm = arm->next;
            }

            print_indent(out, depth);
            fputs("}\n", out);
            break;
        }

        default:
            print_indent(out, depth);
            fputs("<unknown-statement>\n", out);
            break;
    }
}

/* =====================================================
   Declaration printer
   ===================================================== */

static void print_declaration(
    const AstDecl* declaration,
    FILE* out,
    int depth
) {
    while (declaration) {
        switch (declaration->kind) {
            case AST_DECL_FUNCTION: {
                const AstFunction* function = &declaration->function;

                print_indent(out, depth);
                fprintf(
                    out,
                    "define %s(",
                    function->name ? function->name : "<function>"
                );

                const AstParameter* parameter = function->parameters;
                bool first = true;

                while (parameter) {
                    if (!first) {
                        fputs(", ", out);
                    }

                    fprintf(
                        out,
                        "%s: ",
                        parameter->name ? parameter->name : "<parameter>"
                    );
                    print_type(parameter->type, out);

                    first = false;
                    parameter = parameter->next;
                }

                fputs(") :: ", out);
                print_type(function->return_type, out);
                fputs("\n", out);

                print_statement(function->body, out, depth);
                break;
            }

            case AST_DECL_STRUCT: {
                const AstStruct* structure = &declaration->structure;

                print_indent(out, depth);
                fprintf(
                    out,
                    "struct %s {\n",
                    structure->name ? structure->name : "<struct>"
                );

                const AstField* field = structure->fields;

                while (field) {
                    print_indent(out, depth + 1);
                    fprintf(
                        out,
                        "%s: ",
                        field->name ? field->name : "<field>"
                    );
                    print_type(field->type, out);
                    fputs("\n", out);
                    field = field->next;
                }

                print_indent(out, depth);
                fputs("}\n", out);
                break;
            }

            case AST_DECL_ENUM: {
                const AstEnum* enumeration = &declaration->enumeration;

                print_indent(out, depth);
                fprintf(
                    out,
                    "enum %s {\n",
                    enumeration->name ? enumeration->name : "<enum>"
                );

                const AstEnumVariant* variant = enumeration->variants;

                while (variant) {
                    print_indent(out, depth + 1);
                    fputs(
                        variant->name ? variant->name : "<variant>",
                        out
                    );

                    if (variant->payload_count > 0) {
                        fputc('(', out);

                        for (size_t i = 0; i < variant->payload_count; i++) {
                            if (i > 0) {
                                fputs(", ", out);
                            }
                            print_type(variant->payload_types[i], out);
                        }

                        fputc(')', out);
                    }

                    fputs("\n", out);
                    variant = variant->next;
                }

                print_indent(out, depth);
                fputs("}\n", out);
                break;
            }

            case AST_DECL_BIND:
                print_indent(out, depth);
                fprintf(
                    out,
                    "bind %s.%s",
                    declaration->bind.unit_name
                        ? declaration->bind.unit_name : "<unit>",
                    declaration->bind.symbol_name
                        ? declaration->bind.symbol_name : "<symbol>"
                );

                if (declaration->bind.alias) {
                    fprintf(out, " as %s", declaration->bind.alias);
                }

                fputs("\n", out);
                break;

            default:
                print_indent(out, depth);
                fputs("<unknown-declaration>\n", out);
                break;
        }

        declaration = declaration->next;
    }
}

/* =====================================================
   Program printer
   ===================================================== */

void ast_print_program(const AstProgram* program, FILE* output) {
    if (!output) {
        return;
    }

    if (!program) {
        fputs("<null-program>\n", output);
        return;
    }

    fputs("===== MIXALL AST =====\n", output);

    const AstUnit* unit = program->units;

    while (unit) {
        fprintf(
            output,
            "\nunit %s\n",
            unit->name ? unit->name : "<unnamed>"
        );

        fprintf(output, "    target: %s\n", target_name(unit->target));
        fprintf(
            output,
            "    memory: %s\n",
            memory_name(unit->memory_mode)
        );
        fprintf(
            output,
            "    types: %s\n",
            type_mode_name(unit->type_mode)
        );
        fprintf(
            output,
            "    unsafe: %s\n",
            unit->unsafe_mode ? "true" : "false"
        );

        fputs("    declarations:\n", output);
        print_declaration(unit->declarations, output, 2);

        unit = unit->next;
    }

    fputs("\n===== END AST =====\n", output);
}
