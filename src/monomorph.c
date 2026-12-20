#include "monomorph.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct {
    const char** param_names;
    AstType** arg_types;
    size_t count;
} TypeSubstMap;

typedef struct MonoInstance {
    char* mangled_name;
    struct MonoInstance* next;
} MonoInstance;

typedef struct {
    AstUnit** units;
    size_t unit_count;
    MonoInstance* instances;
    bool had_error;
} MonoContext;

static char* mono_strdup(const char* s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char* copy = malloc(len + 1);
    if (!copy) return NULL;
    memcpy(copy, s, len + 1);
    return copy;
}

static bool mono_has_instance(MonoContext* ctx, const char* mangled_name) {
    for (MonoInstance* cur = ctx->instances; cur; cur = cur->next) {
        if (strcmp(cur->mangled_name, mangled_name) == 0) {
            return true;
        }
    }
    return false;
}

static bool mono_record_instance(MonoContext* ctx, const char* mangled_name) {
    MonoInstance* inst = calloc(1, sizeof(MonoInstance));
    if (!inst) return false;
    inst->mangled_name = mono_strdup(mangled_name);
    if (!inst->mangled_name) {
        free(inst);
        return false;
    }
    inst->next = ctx->instances;
    ctx->instances = inst;
    return true;
}

static void mono_free_instances(MonoContext* ctx) {
    MonoInstance* cur = ctx->instances;
    while (cur) {
        MonoInstance* next = cur->next;
        free(cur->mangled_name);
        free(cur);
        cur = next;
    }
    ctx->instances = NULL;
}

/*
- Build mangled identifier suffix for a concrete type (e.g., *u8 -> ptr_u8).
 */
static void mangle_type_into(const AstType* type, char* buf, size_t cap, size_t* pos) {
    if (!type || *pos + 1 >= cap) return;

    switch (type->kind) {
        case AST_TYPE_NAMED:
            if (type->name) {
                *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%s", type->name);
            }
            break;

        case AST_TYPE_POINTER:
            *pos += (size_t)snprintf(buf + *pos, cap - *pos, "ptr_");
            mangle_type_into(type->element_type, buf, cap, pos);
            break;

        case AST_TYPE_ARRAY:
            *pos += (size_t)snprintf(buf + *pos, cap - *pos, "arr%zu_", type->array_size);
            mangle_type_into(type->element_type, buf, cap, pos);
            break;

        case AST_TYPE_GENERIC:
            if (type->name) {
                *pos += (size_t)snprintf(buf + *pos, cap - *pos, "%s", type->name);
            }
            for (size_t i = 0; i < type->generic_count; i++) {
                *pos += (size_t)snprintf(buf + *pos, cap - *pos, "__");
                mangle_type_into(type->generic_args[i], buf, cap, pos);
            }
            break;
    }
}

static char* build_mangled_name(
    const char* base_name,
    AstType** args,
    size_t count
) {
    char buf[512];
    size_t pos = 0;
    pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "%s", base_name);

    for (size_t i = 0; i < count; i++) {
        pos += (size_t)snprintf(buf + pos, sizeof(buf) - pos, "__");
        mangle_type_into(args[i], buf, sizeof(buf), &pos);
    }

    return mono_strdup(buf);
}

static AstType* subst_lookup(const TypeSubstMap* map, const char* name) {
    if (!map || !name) return NULL;
    for (size_t i = 0; i < map->count; i++) {
        if (map->param_names[i] && strcmp(map->param_names[i], name) == 0) {
            return map->arg_types[i];
        }
    }
    return NULL;
}

static AstType* clone_and_subst_type(
    MonoContext* ctx,
    const AstType* type,
    const TypeSubstMap* map
);

static AstDecl* find_generic_struct(
    MonoContext* ctx,
    const char* name,
    AstUnit** out_unit
) {
    for (size_t u = 0; u < ctx->unit_count; u++) {
        AstUnit* unit = ctx->units[u];
        if (!unit) continue;
        for (AstDecl* d = unit->declarations; d; d = d->next) {
            if (d->kind == AST_DECL_STRUCT &&
                d->structure.generic_params != NULL &&
                d->structure.name &&
                strcmp(d->structure.name, name) == 0) {
                if (out_unit) *out_unit = unit;
                return d;
            }
        }
    }
    return NULL;
}

static AstDecl* find_generic_function(
    MonoContext* ctx,
    const char* name,
    AstUnit** out_unit
) {
    for (size_t u = 0; u < ctx->unit_count; u++) {
        AstUnit* unit = ctx->units[u];
        if (!unit) continue;
        for (AstDecl* d = unit->declarations; d; d = d->next) {
            if (d->kind == AST_DECL_FUNCTION &&
                d->function.generic_params != NULL &&
                d->function.name &&
                strcmp(d->function.name, name) == 0) {
                if (out_unit) *out_unit = unit;
                return d;
            }
        }
    }
    return NULL;
}

static char* instantiate_struct(
    MonoContext* ctx,
    const char* base_name,
    AstType** concrete_args,
    size_t arg_count,
    AstLocation loc
);

static char* instantiate_function(
    MonoContext* ctx,
    const char* base_name,
    AstType** concrete_args,
    size_t arg_count,
    AstLocation loc
);

static AstType* clone_and_subst_type(
    MonoContext* ctx,
    const AstType* type,
    const TypeSubstMap* map
) {
    if (!type) return NULL;

    if (type->kind == AST_TYPE_NAMED && type->name) {
        AstType* replacement = subst_lookup(map, type->name);
        if (replacement) {
            return clone_and_subst_type(ctx, replacement, NULL);
        }

        AstType* copy = calloc(1, sizeof(AstType));
        if (!copy) return NULL;
        copy->kind = AST_TYPE_NAMED;
        copy->location = type->location;
        copy->name = mono_strdup(type->name);
        return copy;
    }

    if (type->kind == AST_TYPE_POINTER) {
        AstType* copy = calloc(1, sizeof(AstType));
        if (!copy) return NULL;
        copy->kind = AST_TYPE_POINTER;
        copy->location = type->location;
        copy->element_type = clone_and_subst_type(ctx, type->element_type, map);
        return copy;
    }

    if (type->kind == AST_TYPE_ARRAY) {
        AstType* copy = calloc(1, sizeof(AstType));
        if (!copy) return NULL;
        copy->kind = AST_TYPE_ARRAY;
        copy->location = type->location;
        copy->array_size = type->array_size;
        copy->element_type = clone_and_subst_type(ctx, type->element_type, map);
        return copy;
    }

    if (type->kind == AST_TYPE_GENERIC) {
        AstType** resolved_args = calloc(type->generic_count, sizeof(AstType*));
        if (!resolved_args && type->generic_count > 0) return NULL;

        for (size_t i = 0; i < type->generic_count; i++) {
            resolved_args[i] = clone_and_subst_type(ctx, type->generic_args[i], map);
            if (!resolved_args[i]) {
                for (size_t j = 0; j < i; j++) ast_type_free(resolved_args[j]);
                free(resolved_args);
                return NULL;
            }
        }

        char* specialized_name = instantiate_struct(
            ctx,
            type->name,
            resolved_args,
            type->generic_count,
            type->location
        );

        for (size_t i = 0; i < type->generic_count; i++) {
            ast_type_free(resolved_args[i]);
        }
        free(resolved_args);

        if (!specialized_name) {
            ctx->had_error = true;
            return NULL;
        }

        AstType* copy = calloc(1, sizeof(AstType));
        if (!copy) {
            free(specialized_name);
            return NULL;
        }
        copy->kind = AST_TYPE_NAMED;
        copy->location = type->location;
        copy->name = specialized_name;
        return copy;
    }

    return NULL;
}

static size_t compute_type_size(MonoContext* ctx, const AstType* type);

static AstExpr* clone_and_subst_expr(
    MonoContext* ctx,
    const AstExpr* expr,
    const TypeSubstMap* map
);

static AstStmt* clone_and_subst_stmt(
    MonoContext* ctx,
    const AstStmt* stmt,
    const TypeSubstMap* map
);

static AstExpr* clone_and_subst_expr(
    MonoContext* ctx,
    const AstExpr* expr,
    const TypeSubstMap* map
) {
    if (!expr) return NULL;

    AstExpr* copy = calloc(1, sizeof(AstExpr));
    if (!copy) return NULL;
    copy->kind = expr->kind;
    copy->location = expr->location;

    switch (expr->kind) {
        case AST_EXPR_INTEGER:
            copy->integer_value = expr->integer_value;
            break;

        case AST_EXPR_FLOAT:
            copy->float_value = expr->float_value;
            break;

        case AST_EXPR_CHAR:
            copy->char_value = expr->char_value;
            break;

        case AST_EXPR_STRING:
            copy->string_value = mono_strdup(expr->string_value);
            break;

        case AST_EXPR_BOOLEAN:
            copy->boolean_value = expr->boolean_value;
            break;

        case AST_EXPR_IDENTIFIER:
            copy->identifier = mono_strdup(expr->identifier);
            break;

        case AST_EXPR_UNARY:
            copy->unary.op = expr->unary.op;
            copy->unary.operand =
                clone_and_subst_expr(ctx, expr->unary.operand, map);
            break;

        case AST_EXPR_BINARY:
        case AST_EXPR_ASSIGN:
            copy->binary.op = expr->binary.op;
            copy->binary.left =
                clone_and_subst_expr(ctx, expr->binary.left, map);
            copy->binary.right =
                clone_and_subst_expr(ctx, expr->binary.right, map);
            break;

        case AST_EXPR_CAST:
            copy->cast.expression =
                clone_and_subst_expr(ctx, expr->cast.expression, map);
            copy->cast.target_type =
                clone_and_subst_type(ctx, expr->cast.target_type, map);
            break;

        case AST_EXPR_INDEX:
            copy->index.object =
                clone_and_subst_expr(ctx, expr->index.object, map);
            copy->index.index =
                clone_and_subst_expr(ctx, expr->index.index, map);
            break;

        case AST_EXPR_RANGE:
            copy->range.start = clone_and_subst_expr(ctx, expr->range.start, map);
            copy->range.end = clone_and_subst_expr(ctx, expr->range.end, map);
            break;

        case AST_EXPR_MEMBER:
            copy->member.object =
                clone_and_subst_expr(ctx, expr->member.object, map);
            copy->member.member_name =
                mono_strdup(expr->member.member_name);
            copy->member.is_variant_access =
                expr->member.is_variant_access;
            break;

        case AST_EXPR_ARRAY:
            copy->array.element_count = expr->array.element_count;
            if (expr->array.element_count > 0) {
                copy->array.elements =
                    calloc(expr->array.element_count, sizeof(AstExpr*));
                for (size_t i = 0; i < expr->array.element_count; i++) {
                    copy->array.elements[i] =
                        clone_and_subst_expr(ctx, expr->array.elements[i], map);
                }
            }
            break;

        case AST_EXPR_CALL: {
            copy->call.argument_count = expr->call.argument_count;
            if (expr->call.argument_count > 0) {
                copy->call.arguments =
                    calloc(expr->call.argument_count, sizeof(AstExpr*));
                for (size_t i = 0; i < expr->call.argument_count; i++) {
                    copy->call.arguments[i] =
                        clone_and_subst_expr(ctx, expr->call.arguments[i], map);
                }
            }
            if (expr->call.generic_count > 0 &&
                expr->call.callee &&
                expr->call.callee->kind == AST_EXPR_IDENTIFIER) {
                AstType** resolved_args =
                    calloc(expr->call.generic_count, sizeof(AstType*));
                for (size_t i = 0; i < expr->call.generic_count; i++) {
                    resolved_args[i] =
                        clone_and_subst_type(ctx, expr->call.generic_args[i], map);
                }
                char* specialized_fn = instantiate_function(
                    ctx,
                    expr->call.callee->identifier,
                    resolved_args,
                    expr->call.generic_count,
                    expr->location
                );
                for (size_t i = 0; i < expr->call.generic_count; i++) {
                    ast_type_free(resolved_args[i]);
                }
                free(resolved_args);
                if (!specialized_fn) {
                    ctx->had_error = true;
                    ast_expr_free(copy);
                    return NULL;
                }
                AstExpr* callee_id = calloc(1, sizeof(AstExpr));
                callee_id->kind = AST_EXPR_IDENTIFIER;
                callee_id->location = expr->call.callee->location;
                callee_id->identifier = specialized_fn;
                copy->call.callee = callee_id;
            } else {
                copy->call.callee =
                    clone_and_subst_expr(ctx, expr->call.callee, map);
            }
            break;
        }

        case AST_EXPR_STRUCT_INIT: {
            if (expr->struct_init.generic_count > 0) {
                AstType** resolved_args =
                    calloc(expr->struct_init.generic_count, sizeof(AstType*));
                for (size_t i = 0; i < expr->struct_init.generic_count; i++) {
                    resolved_args[i] = clone_and_subst_type(
                        ctx,
                        expr->struct_init.generic_args[i],
                        map
                    );
                }
                char* specialized_struct = instantiate_struct(
                    ctx,
                    expr->struct_init.type_name,
                    resolved_args,
                    expr->struct_init.generic_count,
                    expr->location
                );
                for (size_t i = 0; i < expr->struct_init.generic_count; i++) {
                    ast_type_free(resolved_args[i]);
                }
                free(resolved_args);
                if (!specialized_struct) {
                    ctx->had_error = true;
                    ast_expr_free(copy);
                    return NULL;
                }
                copy->struct_init.type_name = specialized_struct;
            } else {
                copy->struct_init.type_name =
                    mono_strdup(expr->struct_init.type_name);
            }
            AstStructInitField** tail = &copy->struct_init.fields;
            for (const AstStructInitField* f = expr->struct_init.fields;
                 f;
                 f = f->next) {
                AstStructInitField* fc = calloc(1, sizeof(AstStructInitField));
                fc->name = mono_strdup(f->name);
                fc->value = clone_and_subst_expr(ctx, f->value, map);
                *tail = fc;
                tail = &fc->next;
            }
            break;
        }

        case AST_EXPR_TYPE_INTRINSIC: {
            AstType* resolved =
                clone_and_subst_type(ctx, expr->type_intrinsic.target_type, map);
            if (!resolved) {
                ctx->had_error = true;
                free(copy);
                return NULL;
            }
            if (expr->type_intrinsic.kind == TYPE_INTRINSIC_SIZE_OF) {
                size_t sz = compute_type_size(ctx, resolved);
                ast_type_free(resolved);
                copy->kind = AST_EXPR_INTEGER;
                copy->integer_value = (uint64_t)sz;
            }
            break;
        }        

    }

    return copy;
}

static AstStmt* clone_and_subst_stmt(
    MonoContext* ctx,
    const AstStmt* stmt,
    const TypeSubstMap* map
) {
    if (!stmt) return NULL;

    AstStmt* copy = calloc(1, sizeof(AstStmt));
    if (!copy) return NULL;
    copy->kind = stmt->kind;
    copy->location = stmt->location;

    switch (stmt->kind) {
        case AST_STMT_BLOCK: {
            AstStmtList** tail = &copy->block.statements;
            for (const AstStmtList* item = stmt->block.statements;
                 item;
                 item = item->next) {
                AstStmtList* item_copy = calloc(1, sizeof(AstStmtList));
                if (item_copy) {
                    item_copy->statement =
                        clone_and_subst_stmt(ctx, item->statement, map);
                    *tail = item_copy;
                    tail = &item_copy->next;
                }
            }
            break;
        }

        case AST_STMT_LET:
        case AST_STMT_CONST:
            copy->variable.name = mono_strdup(stmt->variable.name);
            copy->variable.type = clone_and_subst_type(ctx, stmt->variable.type, map);
            copy->variable.initializer =
                clone_and_subst_expr(ctx, stmt->variable.initializer, map);
            break;

        case AST_STMT_EXPRESSION:
            copy->expression_stmt.expression = clone_and_subst_expr(ctx, stmt->expression_stmt.expression, map);
            break;

        case AST_STMT_IF:
            copy->if_stmt.condition =
                clone_and_subst_expr(ctx, stmt->if_stmt.condition, map);
            copy->if_stmt.then_branch =
                clone_and_subst_stmt(ctx, stmt->if_stmt.then_branch, map);
            copy->if_stmt.else_branch =
                clone_and_subst_stmt(ctx, stmt->if_stmt.else_branch, map);
            break;

        case AST_STMT_WHILE:
            copy->while_stmt.condition =
                clone_and_subst_expr(ctx, stmt->while_stmt.condition, map);
            copy->while_stmt.body =
                clone_and_subst_stmt(ctx, stmt->while_stmt.body, map);
            break;

        case AST_STMT_FOR:
            copy->for_stmt.variable = mono_strdup(stmt->for_stmt.variable);
            copy->for_stmt.iterable =
                clone_and_subst_expr(ctx, stmt->for_stmt.iterable, map);
            copy->for_stmt.body =
                clone_and_subst_stmt(ctx, stmt->for_stmt.body, map);
            break;

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            break;

        case AST_STMT_MATCH: {
            copy->match_stmt.value =
                clone_and_subst_expr(ctx, stmt->match_stmt.value, map);
            AstMatchArm** tail = &copy->match_stmt.arms;
            for (const AstMatchArm* arm = stmt->match_stmt.arms; arm; arm = arm->next) {
                AstMatchArm* ac = calloc(1, sizeof(AstMatchArm));
                ac->is_wildcard = arm->is_wildcard;
                ac->pattern = clone_and_subst_expr(ctx, arm->pattern, map);
                ac->body = clone_and_subst_stmt(ctx, arm->body, map);
                *tail = ac;
                tail = &ac->next;
            }
            break;
        }

        case AST_STMT_RETURN:
            copy->return_stmt.value =
                clone_and_subst_expr(ctx, stmt->return_stmt.value, map);
            break;

        case AST_STMT_UNSAFE:
            copy->unsafe_stmt.body =
                clone_and_subst_stmt(ctx, stmt->unsafe_stmt.body, map);
            break;
    }

    return copy;
}

static void unit_append_decl(AstUnit* unit, AstDecl* decl) {
    if (!unit->declarations) {
        unit->declarations = decl;
        return;
    }
    AstDecl* cur = unit->declarations;
    while (cur->next) {
        cur = cur->next;
    }
    cur->next = decl;
}

static char* instantiate_struct(
    MonoContext* ctx,
    const char* base_name,
    AstType** concrete_args,
    size_t arg_count,
    AstLocation loc
) {
    AstUnit* owner_unit = NULL;
    AstDecl* template_decl = find_generic_struct(ctx, base_name, &owner_unit);
    if (!template_decl) {
        fprintf(
            stderr,
            "[Generic Error] Line %d: Unknown generic struct '%s'\n",
            loc.line,
            base_name ? base_name : ""
        );
        return NULL;
    }

    size_t expected_params = 0;
    for (AstTypeParam* p = template_decl->structure.generic_params; p; p = p->next) {
        expected_params++;
    }

    if (expected_params != arg_count) {
        fprintf(
            stderr,
            "[Generic Error] Line %d: Struct '%s' expects %zu type argument(s), got %zu\n",
            loc.line,
            base_name,
            expected_params,
            arg_count
        );
        return NULL;
    }

    char* mangled = build_mangled_name(base_name, concrete_args, arg_count);
    if (!mangled) return NULL;
    if (mono_has_instance(ctx, mangled)) {
        return mangled;
    }
    if (!mono_record_instance(ctx, mangled)) {
        free(mangled);
        return NULL;
    }

    const char** param_names = calloc(expected_params, sizeof(const char*));
    size_t idx = 0;
    for (AstTypeParam* p = template_decl->structure.generic_params; p; p = p->next) {
        param_names[idx++] = p->name;
    }

    TypeSubstMap map = {
        .param_names = param_names,
        .arg_types = concrete_args,
        .count = expected_params
    };

    AstDecl* specialized = calloc(1, sizeof(AstDecl));
    specialized->kind = AST_DECL_STRUCT;
    specialized->structure.name = mono_strdup(mangled);
    specialized->structure.location = template_decl->structure.location;

    AstField** field_tail = &specialized->structure.fields;
    for (const AstField* f = template_decl->structure.fields; f; f = f->next) {
        AstField* fc = calloc(1, sizeof(AstField));
        fc->name = mono_strdup(f->name);
        fc->type = clone_and_subst_type(ctx, f->type, &map);
        *field_tail = fc;
        field_tail = &fc->next;
    }

    free(param_names);
    unit_append_decl(owner_unit, specialized);
    return mangled;
}

static char* instantiate_function(
    MonoContext* ctx,
    const char* base_name,
    AstType** concrete_args,
    size_t arg_count,
    AstLocation loc
) {
    AstUnit* owner_unit = NULL;
    AstDecl* template_decl = find_generic_function(ctx, base_name, &owner_unit);
    if (!template_decl) {
        fprintf(
            stderr,
            "[Generic Error] Line %d: Unknown generic function '%s'\n",
            loc.line,
            base_name ? base_name : ""
        );
        return NULL;
    }

    size_t expected_params = 0;
    for (AstTypeParam* p = template_decl->function.generic_params; p; p = p->next) {
        expected_params++;
    }

    if (expected_params != arg_count) {
        fprintf(
            stderr,
            "[Generic Error] Line %d: Function '%s' expects %zu type argument(s), got %zu\n",
            loc.line,
            base_name,
            expected_params,
            arg_count
        );
        return NULL;
    }

    char* mangled = build_mangled_name(base_name, concrete_args, arg_count);
    if (!mangled) return NULL;
    if (mono_has_instance(ctx, mangled)) {
        return mangled;
    }
    if (!mono_record_instance(ctx, mangled)) {
        free(mangled);
        return NULL;
    }

    const char** param_names = calloc(expected_params, sizeof(const char*));
    size_t idx = 0;
    for (AstTypeParam* p = template_decl->function.generic_params; p; p = p->next) {
        param_names[idx++] = p->name;
    }

    TypeSubstMap map = {
        .param_names = param_names,
        .arg_types = concrete_args,
        .count = expected_params
    };

    AstDecl* specialized = calloc(1, sizeof(AstDecl));
    specialized->kind = AST_DECL_FUNCTION;
    specialized->function.name = mono_strdup(mangled);
    specialized->function.location = template_decl->function.location;
    specialized->function.is_external = template_decl->function.is_external;
    specialized->function.abi_name = mono_strdup(template_decl->function.abi_name);
    specialized->function.return_type =
        clone_and_subst_type(ctx, template_decl->function.return_type, &map);

    AstParameter** param_tail = &specialized->function.parameters;
    for (const AstParameter* p = template_decl->function.parameters; p; p = p->next) {
        AstParameter* pc = calloc(1, sizeof(AstParameter));
        pc->name = mono_strdup(p->name);
        pc->type = clone_and_subst_type(ctx, p->type, &map);
        *param_tail = pc;
        param_tail = &pc->next;
    }

    specialized->function.body =
        clone_and_subst_stmt(ctx, template_decl->function.body, &map);

    free(param_names);
    unit_append_decl(owner_unit, specialized);
    return mangled;
}

/*
- In-place rewriting of non-generic declarations to instantiate generic uses.
 */
static void rewrite_type_in_place(MonoContext* ctx, AstType** type_ptr) {
    if (!type_ptr || !*type_ptr) return;
    AstType* t = *type_ptr;

    if (t->kind == AST_TYPE_POINTER || t->kind == AST_TYPE_ARRAY) {
        rewrite_type_in_place(ctx, &t->element_type);
        return;
    }

    if (t->kind == AST_TYPE_GENERIC) {
        for (size_t i = 0; i < t->generic_count; i++) {
            rewrite_type_in_place(ctx, &t->generic_args[i]);
        }

        char* specialized_name = instantiate_struct(
            ctx,
            t->name,
            t->generic_args,
            t->generic_count,
            t->location
        );
        if (!specialized_name) {
            ctx->had_error = true;
            return;
        }

        for (size_t i = 0; i < t->generic_count; i++) {
            ast_type_free(t->generic_args[i]);
        }
        free(t->generic_args);
        t->generic_args = NULL;
        t->generic_count = 0;

        free(t->name);
        t->name = specialized_name;
        t->kind = AST_TYPE_NAMED;
    }
}

static void rewrite_expr_in_place(MonoContext* ctx, AstExpr* expr);

static void rewrite_stmt_in_place(MonoContext* ctx, AstStmt* stmt) {
    if (!stmt) return;

    switch (stmt->kind) {
        case AST_STMT_BLOCK:
            for (AstStmtList* item = stmt->block.statements;
                 item;
                 item = item->next) {
                rewrite_stmt_in_place(ctx, item->statement);
            }
            break;

        case AST_STMT_LET:
        case AST_STMT_CONST:
            rewrite_type_in_place(ctx, &stmt->variable.type);
            rewrite_expr_in_place(ctx, stmt->variable.initializer);
            break;

        case AST_STMT_EXPRESSION:
            rewrite_expr_in_place(ctx, stmt->expression_stmt.expression);
            break;

        case AST_STMT_IF:
            rewrite_expr_in_place(ctx, stmt->if_stmt.condition);
            rewrite_stmt_in_place(ctx, stmt->if_stmt.then_branch);
            rewrite_stmt_in_place(ctx, stmt->if_stmt.else_branch);
            break;

        case AST_STMT_WHILE:
            rewrite_expr_in_place(ctx, stmt->while_stmt.condition);
            rewrite_stmt_in_place(ctx, stmt->while_stmt.body);
            break;

        case AST_STMT_FOR:
            rewrite_expr_in_place(ctx, stmt->for_stmt.iterable);
            rewrite_stmt_in_place(ctx, stmt->for_stmt.body);
            break;

        case AST_STMT_BREAK:
        case AST_STMT_CONTINUE:
            break;

        case AST_STMT_MATCH:
            rewrite_expr_in_place(ctx, stmt->match_stmt.value);
            for (AstMatchArm* arm = stmt->match_stmt.arms; arm; arm = arm->next) {
                rewrite_expr_in_place(ctx, arm->pattern);
                rewrite_stmt_in_place(ctx, arm->body);
            }
            break;

        case AST_STMT_RETURN:
            rewrite_expr_in_place(ctx, stmt->return_stmt.value);
            break;

        case AST_STMT_UNSAFE:
            rewrite_stmt_in_place(ctx, stmt->unsafe_stmt.body);
            break;
    }
}

static void rewrite_expr_in_place(MonoContext* ctx, AstExpr* expr) {
    if (!expr) return;

    switch (expr->kind) {
        case AST_EXPR_INTEGER:
        case AST_EXPR_FLOAT:
        case AST_EXPR_CHAR:
        case AST_EXPR_STRING:
        case AST_EXPR_BOOLEAN:
        case AST_EXPR_IDENTIFIER:
            break;

        case AST_EXPR_UNARY:
            rewrite_expr_in_place(ctx, expr->unary.operand);
            break;

        case AST_EXPR_BINARY:
        case AST_EXPR_ASSIGN:
            rewrite_expr_in_place(ctx, expr->binary.left);
            rewrite_expr_in_place(ctx, expr->binary.right);
            break;

        case AST_EXPR_CAST:
            rewrite_expr_in_place(ctx, expr->cast.expression);
            rewrite_type_in_place(ctx, &expr->cast.target_type);
            break;

        case AST_EXPR_INDEX:
            rewrite_expr_in_place(ctx, expr->index.object);
            rewrite_expr_in_place(ctx, expr->index.index);
            break;

        case AST_EXPR_RANGE:
            rewrite_expr_in_place(ctx, expr->range.start);
            rewrite_expr_in_place(ctx, expr->range.end);
            break;

        case AST_EXPR_MEMBER:
            rewrite_expr_in_place(ctx, expr->member.object);
            break;

        case AST_EXPR_ARRAY:
            for (size_t i = 0; i < expr->array.element_count; i++) {
                rewrite_expr_in_place(ctx, expr->array.elements[i]);
            }
            break;

        case AST_EXPR_CALL:
            for (size_t i = 0; i < expr->call.argument_count; i++) {
                rewrite_expr_in_place(ctx, expr->call.arguments[i]);
            }
            if (expr->call.generic_count > 0 &&
                expr->call.callee &&
                expr->call.callee->kind == AST_EXPR_IDENTIFIER) {
                for (size_t i = 0; i < expr->call.generic_count; i++) {
                    rewrite_type_in_place(ctx, &expr->call.generic_args[i]);
                }
                char* specialized_fn = instantiate_function(
                    ctx,
                    expr->call.callee->identifier,
                    expr->call.generic_args,
                    expr->call.generic_count,
                    expr->location
                );
                if (!specialized_fn) {
                    ctx->had_error = true;
                    return;
                }
                for (size_t i = 0; i < expr->call.generic_count; i++) {
                    ast_type_free(expr->call.generic_args[i]);
                }
                free(expr->call.generic_args);
                expr->call.generic_args = NULL;
                expr->call.generic_count = 0;
                free(expr->call.callee->identifier);
                expr->call.callee->identifier = specialized_fn;
            } else {
                rewrite_expr_in_place(ctx, expr->call.callee);
            }
            break;

        case AST_EXPR_STRUCT_INIT:
            if (expr->struct_init.generic_count > 0) {
                for (size_t i = 0; i < expr->struct_init.generic_count; i++) {
                    rewrite_type_in_place(ctx, &expr->struct_init.generic_args[i]);
                }
                char* specialized_struct = instantiate_struct(
                    ctx,
                    expr->struct_init.type_name,
                    expr->struct_init.generic_args,
                    expr->struct_init.generic_count,
                    expr->location
                );
                if (!specialized_struct) {
                    ctx->had_error = true;
                    return;
                }
                for (size_t i = 0; i < expr->struct_init.generic_count; i++) {
                    ast_type_free(expr->struct_init.generic_args[i]);
                }
                free(expr->struct_init.generic_args);
                expr->struct_init.generic_args = NULL;
                expr->struct_init.generic_count = 0;
                free(expr->struct_init.type_name);
                expr->struct_init.type_name = specialized_struct;
            }
            for (AstStructInitField* f = expr->struct_init.fields; f; f = f->next) {
                rewrite_expr_in_place(ctx, f->value);
            }
            break;

        case AST_EXPR_TYPE_INTRINSIC: {
            rewrite_type_in_place(ctx, &expr->type_intrinsic.target_type);
            if (expr->type_intrinsic.kind == TYPE_INTRINSIC_SIZE_OF) {
                size_t sz = compute_type_size(ctx, expr->type_intrinsic.target_type);
                ast_type_free(expr->type_intrinsic.target_type);
                expr->type_intrinsic.target_type = NULL;
                expr->kind = AST_EXPR_INTEGER;
                expr->integer_value = (uint64_t)sz;
            }
            break;
        }

    }
}

bool monomorphize_units(AstUnit** units, size_t unit_count) {
    if (!units || unit_count == 0) return true;

    MonoContext ctx = {
        .units = units,
        .unit_count = unit_count,
        .instances = NULL,
        .had_error = false
    };

    for (size_t u = 0; u < unit_count; u++) {
        AstUnit* unit = units[u];
        if (!unit) continue;

        /* Iterate up to the original declarations; newly appended ones are already specialized */
        AstDecl* last_orig = NULL;
        for (AstDecl* d = unit->declarations; d; d = d->next) {
            last_orig = d;
        }

        for (AstDecl* d = unit->declarations; d; d = d->next) {
            if (d->kind == AST_DECL_STRUCT) {
                if (d->structure.generic_params == NULL) {
                    for (AstField* f = d->structure.fields; f; f = f->next) {
                        rewrite_type_in_place(&ctx, &f->type);
                    }
                }
            } else if (d->kind == AST_DECL_FUNCTION) {
                if (d->function.generic_params == NULL) {
                    for (AstParameter* p = d->function.parameters; p; p = p->next) {
                        rewrite_type_in_place(&ctx, &p->type);
                    }
                    rewrite_type_in_place(&ctx, &d->function.return_type);
                    rewrite_stmt_in_place(&ctx, d->function.body);
                }
            }
            if (d == last_orig) break;
        }
    }

    mono_free_instances(&ctx);
    return !ctx.had_error;
}

static size_t compute_type_alignment(MonoContext* ctx, const AstType* type);

static size_t compute_type_size(MonoContext* ctx, const AstType* type) {
    if (!type) return 0;

    if (type->kind == AST_TYPE_POINTER) {
        return 8;
    }

    if (type->kind == AST_TYPE_ARRAY) {
        return type->array_size * compute_type_size(ctx, type->element_type);
    }

    if (type->kind == AST_TYPE_NAMED && type->name) {
        const char* n = type->name;
        if (strcmp(n, "bool") == 0 || strcmp(n, "char") == 0 ||
            strcmp(n, "i8") == 0 || strcmp(n, "u8") == 0) {
            return 1;
        }
        if (strcmp(n, "i16") == 0 || strcmp(n, "u16") == 0) {
            return 2;
        }
        if (strcmp(n, "i32") == 0 || strcmp(n, "u32") == 0 ||
            strcmp(n, "f32") == 0) {
            return 4;
        }
        if (strcmp(n, "i64") == 0 || strcmp(n, "u64") == 0 ||
            strcmp(n, "f64") == 0 || strcmp(n, "string") == 0) {
            return 8;
        }

        /* Look up struct or enum across all units */
        for (size_t u = 0; u < ctx->unit_count; u++) {
            AstUnit* unit = ctx->units[u];
            if (!unit) continue;
            for (AstDecl* d = unit->declarations; d; d = d->next) {
                if (d->kind == AST_DECL_ENUM &&
                    d->enumeration.name &&
                    strcmp(d->enumeration.name, n) == 0) {
                    return 4;
                }
                if (d->kind == AST_DECL_STRUCT &&
                    d->structure.generic_params == NULL &&
                    d->structure.name &&
                    strcmp(d->structure.name, n) == 0) {
                    size_t offset = 0;
                    size_t max_align = 1;
                    for (AstField* f = d->structure.fields; f; f = f->next) {
                        size_t f_size = compute_type_size(ctx, f->type);
                        size_t f_align = compute_type_alignment(ctx, f->type);
                        if (f_align > max_align) max_align = f_align;
                        if (f_align > 0 && (offset % f_align) != 0) {
                            offset += f_align - (offset % f_align);
                        }
                        offset += f_size;
                    }
                    if (max_align > 0 && (offset % max_align) != 0) {
                        offset += max_align - (offset % max_align);
                    }
                    return offset;
                }
            }
        }
    }

    return 0;
}

static size_t compute_type_alignment(MonoContext* ctx, const AstType* type) {
    if (!type) return 1;
    if (type->kind == AST_TYPE_POINTER) return 8;
    if (type->kind == AST_TYPE_ARRAY) return compute_type_alignment(ctx, type->element_type);
    if (type->kind == AST_TYPE_NAMED && type->name) {
        const char* n = type->name;
        if (strcmp(n, "bool") == 0 || strcmp(n, "char") == 0 ||
            strcmp(n, "i8") == 0 || strcmp(n, "u8") == 0) return 1;
        if (strcmp(n, "i16") == 0 || strcmp(n, "u16") == 0) return 2;
        if (strcmp(n, "i32") == 0 || strcmp(n, "u32") == 0 || strcmp(n, "f32") == 0) return 4;
        if (strcmp(n, "i64") == 0 || strcmp(n, "u64") == 0 || strcmp(n, "f64") == 0 || strcmp(n, "string") == 0) return 8;

        for (size_t u = 0; u < ctx->unit_count; u++) {
            AstUnit* unit = ctx->units[u];
            if (!unit) continue;
            for (AstDecl* d = unit->declarations; d; d = d->next) {
                if (d->kind == AST_DECL_ENUM && d->enumeration.name && strcmp(d->enumeration.name, n) == 0) return 4;
                if (d->kind == AST_DECL_STRUCT && d->structure.generic_params == NULL && d->structure.name && strcmp(d->structure.name, n) == 0) {
                    size_t max_align = 1;
                    for (AstField* f = d->structure.fields; f; f = f->next) {
                        size_t fa = compute_type_alignment(ctx, f->type);
                        if (fa > max_align) max_align = fa;
                    }
                    return max_align;
                }
            }
        }
    }
    return 1;
}

