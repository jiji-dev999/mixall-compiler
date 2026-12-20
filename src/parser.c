
#include "parser.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* =====================================================
   Utilities
   ===================================================== */

static char* copy_token(Token token) {
    char* result = malloc((size_t)token.length + 1);

    if (!result) return NULL;

    memcpy(result, token.start, (size_t)token.length);
    result[token.length] = '\0';

    return result;
}

static bool decode_char_token(Token token, char* value) {
    if (!value || token.length < 3 ||
        token.start[0] != '\'' ||
        token.start[token.length - 1] != '\'') {
        return false;
    }

    if (token.length == 3) {
        *value = token.start[1];
        return true;
    }

    if (token.length != 4 || token.start[1] != '\\')
        return false;

    switch (token.start[2]) {
        case 'n':
            *value = '\n';
            return true;

        case 'r':
            *value = '\r';
            return true;

        case 't':
            *value = '\t';
            return true;

        case '0':
            *value = '\0';
            return true;

        case '\\':
            *value = '\\';
            return true;

        case '\'':
            *value = '\'';
            return true;

        case '"':
            *value = '"';
            return true;

        default:
            return false;
    }
}

static char* decode_string_token(Token token) {
    if (token.length < 2 ||
        token.start[0] != '"' ||
        token.start[token.length - 1] != '"') {
        return NULL;
    }

    size_t max_len = (size_t)(token.length - 2);
    char* out = malloc(max_len + 1);
    if (!out) return NULL;

    size_t j = 0;
    for (int i = 1; i < token.length - 1; i++) {
        char c = token.start[i];
        if (c == '\\' && i + 1 < token.length - 1) {
            i++;
            switch (token.start[i]) {
                case 'n':  out[j++] = '\n'; break;
                case 'r':  out[j++] = '\r'; break;
                case 't':  out[j++] = '\t'; break;
                case '0':  out[j++] = '\0'; break;
                case '\\': out[j++] = '\\'; break;
                case '\'': out[j++] = '\''; break;
                case '"':  out[j++] = '"';  break;
                default:   out[j++] = token.start[i]; break;
            }
        } else {
            out[j++] = c;
        }
    }
    out[j] = '\0';
    return out;
}


static void parser_error(Parser* parser, const char* message) {
    if (parser->panic_mode) return;

    parser->panic_mode = true;
    parser->had_error = true;
    parser->error_count++;

    fprintf(stderr, "[Parser Error] Line %d: %s\n",
            parser->current.line, message);
}

static void advance_token(Parser* parser) {
    parser->previous = parser->current;

    for (;;) {
        parser->current = lexer_next_token(&parser->lexer);

        if (parser->current.type != TOKEN_ERROR)
            break;

        parser_error(parser, "Invalid token");
    }

    parser->panic_mode = false;
}

static bool check(Parser* parser, TokenType type) {
    return parser->current.type == type;
}

static bool match(Parser* parser, TokenType type) {
    if (!check(parser, type)) return false;

    advance_token(parser);
    return true;
}

static bool consume(Parser* parser, TokenType type,
                    const char* message) {
    if (check(parser, type)) {
        advance_token(parser);
        return true;
    }

    parser_error(parser, message);
    return false;
}

static bool is_at_end(Parser* parser) {
    return check(parser, TOKEN_EOF);
}

static void synchronize(Parser* parser) {
    parser->panic_mode = false;

    while (!is_at_end(parser)) {
        if (parser->previous.type == TOKEN_SEMICOLON)
            return;

        switch (parser->current.type) {
            case TOKEN_UNIT:
            case TOKEN_DEFINE:
            case TOKEN_STRUCT:
            case TOKEN_ENUM:
            case TOKEN_BIND:
            case TOKEN_LET:
            case TOKEN_CONST:
            case TOKEN_IF:
            case TOKEN_RETURN:
                return;

            default:
                break;
        }

        advance_token(parser);
    }
}

/* =====================================================
   Node allocation
   ===================================================== */

static AstExpr* new_expr(AstExprKind kind, int line) {
    AstExpr* expr = calloc(1, sizeof(AstExpr));

    if (!expr) return NULL;

    expr->kind = kind;
    expr->location.line = line;

    return expr;
}

static AstStmt* new_stmt(AstStmtKind kind, int line) {
    AstStmt* stmt = calloc(1, sizeof(AstStmt));

    if (!stmt) return NULL;

    stmt->kind = kind;
    stmt->location.line = line;

    return stmt;
}

static AstDecl* new_decl(AstDeclKind kind) {
    AstDecl* decl = calloc(1, sizeof(AstDecl));

    if (!decl) return NULL;

    decl->kind = kind;
    return decl;
}

static AstType* new_type(AstTypeKind kind, int line) {
    AstType* type = calloc(1, sizeof(AstType));

    if (!type) return NULL;

    type->kind = kind;
    type->location.line = line;

    return type;
}

/* =====================================================
   Forward declarations
   ===================================================== */

static AstExpr* parse_expression(Parser* parser);
static AstStmt* parse_statement(Parser* parser);
static AstType* parse_type(Parser* parser);
static AstExpr* parse_struct_initializer(
    Parser* parser,
    const char* type_name,
    int line
);

/* =====================================================
   Types
   ===================================================== */

static AstTypeParam* parse_generic_params(Parser* parser) {
    if (!match(parser, TOKEN_LT)) {
        return NULL;
    }

    AstTypeParam* head = NULL;
    AstTypeParam** tail = &head;

    do {
        if (!consume(
                parser,
                TOKEN_IDENT,
                "Expected generic type parameter name"
            )) {
            ast_type_params_free(head);
            return NULL;
        }

        AstTypeParam* param = calloc(1, sizeof(AstTypeParam));
        if (!param) {
            ast_type_params_free(head);
            return NULL;
        }

        param->name = copy_token(parser->previous);
        if (!param->name) {
            free(param);
            ast_type_params_free(head);
            return NULL;
        }

        *tail = param;
        tail = &param->next;
    } while (match(parser, TOKEN_COMMA));

    if (!consume(
            parser,
            TOKEN_GT,
            "Expected '>' after generic type parameters"
        )) {
        ast_type_params_free(head);
        return NULL;
    }

    return head;
}

static bool parse_generic_args(
    Parser* parser,
    AstType*** out_args,
    size_t* out_count
) {
    *out_args = NULL;
    *out_count = 0;

    if (!match(parser, TOKEN_LT)) {
        return true;
    }

    size_t capacity = 0;
    size_t count = 0;
    AstType** args = NULL;

    do {
        AstType* arg = parse_type(parser);
        if (!arg) {
            for (size_t i = 0; i < count; i++) {
                ast_type_free(args[i]);
            }
            free(args);
            return false;
        }

        if (count == capacity) {
            size_t next_capacity = capacity == 0 ? 4 : capacity * 2;
            AstType** resized = realloc(
                args,
                next_capacity * sizeof(AstType*)
            );
            if (!resized) {
                ast_type_free(arg);
                for (size_t i = 0; i < count; i++) {
                    ast_type_free(args[i]);
                }
                free(args);
                return false;
            }
            args = resized;
            capacity = next_capacity;
        }

        args[count++] = arg;
    } while (match(parser, TOKEN_COMMA));

    if (!consume(
            parser,
            TOKEN_GT,
            "Expected '>' after generic type arguments"
        )) {
        for (size_t i = 0; i < count; i++) {
            ast_type_free(args[i]);
        }
        free(args);
        return false;
    }

    *out_args = args;
    *out_count = count;
    return true;
}

static bool looks_like_generic_followed_by(
    Parser* parser,
    TokenType follower
) {
    if (!check(parser, TOKEN_LT)) {
        return false;
    }

    Lexer lookahead = parser->lexer;
    int depth = 1;

    while (depth > 0) {
        Token token = lexer_next_token(&lookahead);

        if (token.type == TOKEN_EOF || token.type == TOKEN_ERROR) {
            return false;
        }

        if (token.type == TOKEN_LT) {
            depth++;
        } else if (token.type == TOKEN_GT) {
            depth--;
        } else if (
            token.type != TOKEN_IDENT &&
            token.type != TOKEN_COMMA &&
            token.type != TOKEN_STAR &&
            token.type != TOKEN_LBRACKET &&
            token.type != TOKEN_RBRACKET &&
            token.type != TOKEN_SEMICOLON &&
            token.type != TOKEN_INT_LIT &&
            !(token.type >= TOKEN_TYPE_I8 &&
              token.type <= TOKEN_TYPE_ANY)
        ) {
            return false;
        }
    }

    Token after = lexer_next_token(&lookahead);
    return after.type == follower;
}

static AstType* parse_type(Parser* parser) {
    int line = parser->current.line;

    if (match(parser, TOKEN_STAR)) {
        AstType* pointer = new_type(
            AST_TYPE_POINTER,
            line
        );

        if (!pointer) {
            return NULL;
        }

        pointer->element_type = parse_type(parser);

        if (!pointer->element_type) {
            ast_type_free(pointer);
            return NULL;
        }

        return pointer;
    }

    if (match(parser, TOKEN_LBRACKET)) {
        AstType* array = new_type(AST_TYPE_ARRAY, line);

        if (!array)
            return NULL;

        array->element_type = parse_type(parser);

        if (!array->element_type ||
            !consume(parser, TOKEN_SEMICOLON,
                     "Expected ';' after array element type")) {
            ast_type_free(array);
            return NULL;
        }

        if (!consume(parser, TOKEN_INT_LIT,
                     "Expected array size")) {
            ast_type_free(array);
            return NULL;
        }

        char* size_text = copy_token(parser->previous);

        if (!size_text) {
            ast_type_free(array);
            return NULL;
        }

        char* end = NULL;
        unsigned long long size = strtoull(
            size_text,
            &end,
            10
        );

        bool valid_size =
            end != size_text &&
            *end == '\0' &&
            size > 0 &&
            size <= (unsigned long long)SIZE_MAX;

        free(size_text);

        if (!valid_size) {
            parser_error(parser, "Invalid array size");
            ast_type_free(array);
            return NULL;
        }

        array->array_size = (size_t)size;

        if (!consume(parser, TOKEN_RBRACKET,
                     "Expected ']' after array type")) {
            ast_type_free(array);
            return NULL;
        }

        return array;
    }

    if (!check(parser, TOKEN_IDENT) &&
        !check(parser, TOKEN_TYPE_I8) &&
        !check(parser, TOKEN_TYPE_I16) &&
        !check(parser, TOKEN_TYPE_I32) &&
        !check(parser, TOKEN_TYPE_I64) &&
        !check(parser, TOKEN_TYPE_U8) &&
        !check(parser, TOKEN_TYPE_U16) &&
        !check(parser, TOKEN_TYPE_U32) &&
        !check(parser, TOKEN_TYPE_U64) &&
        !check(parser, TOKEN_TYPE_F32) &&
        !check(parser, TOKEN_TYPE_F64) &&
        !check(parser, TOKEN_TYPE_BOOL) &&
        !check(parser, TOKEN_TYPE_CHAR) &&
        !check(parser, TOKEN_TYPE_ANY)) {
        parser_error(parser, "Expected a type");
        return NULL;
    }

    AstType* type = new_type(AST_TYPE_NAMED, line);

    if (!type)
        return NULL;

    type->name = copy_token(parser->current);

    advance_token(parser);

    if (check(parser, TOKEN_LT)) {
        if (!parse_generic_args(
                parser,
                &type->generic_args,
                &type->generic_count
            )) {
            ast_type_free(type);
            return NULL;
        }
        type->kind = AST_TYPE_GENERIC;
    }

    return type;
}

/* =====================================================
   Expressions: Pratt parser
   ===================================================== */

static int precedence(TokenType type) {
    switch (type) {
        case TOKEN_EQ:
        case TOKEN_PLUSEQ:
        case TOKEN_MINUSEQ:
        case TOKEN_STAREQ:
        case TOKEN_SLASHEQ:
            return 1;

        case TOKEN_DOTDOT:
            return 2;

        case TOKEN_PIPEPIPE:
            return 3;

        case TOKEN_AMPAMP:
            return 4;

        case TOKEN_PIPE:
            return 5;

        case TOKEN_AMP:
            return 6;

        case TOKEN_EQEQ:
        case TOKEN_BANGEQ:
            return 7;

        case TOKEN_LT:
        case TOKEN_LTEQ:
        case TOKEN_GT:
        case TOKEN_GTEQ:
            return 8;

        case TOKEN_PLUS:
        case TOKEN_MINUS:
            return 9;

        case TOKEN_STAR:
        case TOKEN_SLASH:
        case TOKEN_PERCENT:
            return 10;

        default:
            return 0;
    }
}

static AstOperator token_operator(TokenType type) {
    switch (type) {
        case TOKEN_PLUS: return AST_OP_ADD;
        case TOKEN_MINUS: return AST_OP_SUB;
        case TOKEN_STAR: return AST_OP_MUL;
        case TOKEN_SLASH: return AST_OP_DIV;
        case TOKEN_PERCENT: return AST_OP_MOD;

        case TOKEN_EQEQ: return AST_OP_EQUAL;
        case TOKEN_BANGEQ: return AST_OP_NOT_EQUAL;

        case TOKEN_LT: return AST_OP_LESS;
        case TOKEN_LTEQ: return AST_OP_LESS_EQUAL;
        case TOKEN_GT: return AST_OP_GREATER;
        case TOKEN_GTEQ: return AST_OP_GREATER_EQUAL;

        case TOKEN_AMPAMP: return AST_OP_LOGICAL_AND;
        case TOKEN_PIPEPIPE: return AST_OP_LOGICAL_OR;

        case TOKEN_AMP: return AST_OP_BIT_AND;
        case TOKEN_PIPE: return AST_OP_BIT_OR;

        case TOKEN_EQ: return AST_OP_ASSIGN;
        case TOKEN_PLUSEQ: return AST_OP_ADD_ASSIGN;
        case TOKEN_MINUSEQ: return AST_OP_SUB_ASSIGN;
        case TOKEN_STAREQ: return AST_OP_MUL_ASSIGN;
        case TOKEN_SLASHEQ: return AST_OP_DIV_ASSIGN;

        default: return AST_OP_ADD;
    }
}

static AstExpr* parse_struct_initializer(
    Parser* parser,
    const char* type_name,
    int line
) {
    AstExpr* expr = new_expr(AST_EXPR_STRUCT_INIT, line);

    if (!expr)
        return NULL;

    size_t name_length = strlen(type_name) + 1;

    expr->struct_init.type_name = malloc(name_length);

    if (expr->struct_init.type_name)
        memcpy(
            expr->struct_init.type_name,
            type_name,
            name_length
        );

    if (!expr->struct_init.type_name) {
        ast_expr_free(expr);
        return NULL;
    }

    if (!consume(parser, TOKEN_LBRACE,
                 "Expected '{' after struct type"))
        goto error;

    AstStructInitField** tail = &expr->struct_init.fields;

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        if (!consume(parser, TOKEN_IDENT,
                     "Expected struct field name"))
            goto error;

        AstStructInitField* field =
            calloc(1, sizeof(AstStructInitField));

        if (!field)
            goto error;

        field->name = copy_token(parser->previous);

        if (!field->name) {
            free(field);
            goto error;
        }

        if (!consume(parser, TOKEN_COLON,
                     "Expected ':' after initializer field name")) {
            free(field->name);
            free(field);
            goto error;
        }

        field->value = parse_expression(parser);

        if (!field->value) {
            free(field->name);
            free(field);
            goto error;
        }

        *tail = field;
        tail = &field->next;

        if (match(parser, TOKEN_COMMA)) {
            if (check(parser, TOKEN_RBRACE))
                break;

            continue;
        }

        if (!check(parser, TOKEN_RBRACE)) {
            parser_error(
                parser,
                "Expected ',' or '}' after initializer field"
            );
            goto error;
        }

        break;
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after struct initializer"))
        goto error;

    return expr;

error:
    ast_expr_free(expr);
    return NULL;
}

static bool looks_like_struct_initializer(Parser* parser) {
    if (!check(parser, TOKEN_LBRACE))
        return false;

    Lexer lookahead = parser->lexer;

    Token field = lexer_next_token(&lookahead);

    if (field.type != TOKEN_IDENT)
        return false;

    Token colon = lexer_next_token(&lookahead);

    return colon.type == TOKEN_COLON;
}

static AstExpr* parse_primary(Parser* parser) {
    int line = parser->current.line;

    if (match(parser, TOKEN_INT_LIT)) {
        AstExpr* expr = new_expr(AST_EXPR_INTEGER, line);

        if (expr)
            expr->integer_value = strtoll(
                parser->previous.start, NULL, 10
            );

        return expr;
    }

    if (match(parser, TOKEN_FLOAT_LIT)) {
        AstExpr* expr = new_expr(AST_EXPR_FLOAT, line);

        if (expr)
            expr->float_value = strtod(
                parser->previous.start, NULL
            );

        return expr;
    }

    if (match(parser, TOKEN_STRING_LIT)) {
        char* decoded = decode_string_token(parser->previous);
        if (!decoded) {
            parser_error(parser, "Invalid string literal");
            return NULL;
        }
        AstExpr* expr = new_expr(AST_EXPR_STRING, line);
        if (!expr) {
            free(decoded);
            return NULL;
        }
        expr->string_value = decoded;
        return expr;
    }


    if (match(parser, TOKEN_CHAR_LIT)) {
        char value;

        if (!decode_char_token(parser->previous, &value)) {
            parser_error(
                parser,
                "Invalid character literal"
            );
            return NULL;
        }

        AstExpr* expr = new_expr(AST_EXPR_CHAR, line);

        if (!expr)
            return NULL;

        expr->char_value = value;

        return expr;
    }

    if (match(parser, TOKEN_TRUE) ||
        match(parser, TOKEN_FALSE)) {
        bool value = parser->previous.type == TOKEN_TRUE;

        AstExpr* expr = new_expr(AST_EXPR_BOOLEAN, line);

        if (expr)
            expr->boolean_value = value;

        return expr;
    }

    if (match(parser, TOKEN_LBRACKET)) {
        AstExpr* expr = new_expr(AST_EXPR_ARRAY, line);

        if (!expr)
            return NULL;

        size_t capacity = 0;

        while (!check(parser, TOKEN_RBRACKET) &&
               !is_at_end(parser)) {

            AstExpr* element = parse_expression(parser);

            if (!element) {
                ast_expr_free(expr);
                return NULL;
            }

            if (expr->array.element_count == capacity) {
                size_t next_capacity =
                    capacity == 0 ? 4 : capacity * 2;

                AstExpr** items = realloc(
                    expr->array.elements,
                    next_capacity * sizeof(AstExpr*)
                );

                if (!items) {
                    ast_expr_free(element);
                    ast_expr_free(expr);
                    return NULL;
                }

                expr->array.elements = items;
                capacity = next_capacity;
            }

            expr->array.elements[
                expr->array.element_count++
            ] = element;

            if (match(parser, TOKEN_COMMA)) {
                if (check(parser, TOKEN_RBRACKET))
                    break;

                continue;
            }

            if (!check(parser, TOKEN_RBRACKET)) {
                parser_error(
                    parser,
                    "Expected ',' or ']' after array element"
                );

                ast_expr_free(expr);
                return NULL;
            }

            break;
        }

        if (!consume(
                parser,
                TOKEN_RBRACKET,
                "Expected ']' after array literal"
            )) {
            ast_expr_free(expr);
            return NULL;
        }

        return expr;
    }

    if (match(parser, TOKEN_IDENT)) {
        char* name = copy_token(parser->previous);

        /* C/C++-style type intrinsics: sizeof(Type) */
        if (strcmp(name, "sizeof") == 0 && match(parser, TOKEN_LPAREN)) {
            free(name);
            AstType* target_type = parse_type(parser);
            if (!target_type) {
                return NULL;
            }
            if (!consume(parser, TOKEN_RPAREN, "Expected ')' after type in sizeof")) {
                ast_type_free(target_type);
                return NULL;
            }
            AstExpr* expr = new_expr(AST_EXPR_TYPE_INTRINSIC, line);
            if (!expr) {
                ast_type_free(target_type);
                return NULL;
            }
            expr->type_intrinsic.kind = TYPE_INTRINSIC_SIZE_OF;
            expr->type_intrinsic.target_type = target_type;
            return expr;
        }

        /* Rust/Modern-style type intrinsics: size_of<Type>() */
        if (strcmp(name, "size_of") == 0 &&
            looks_like_generic_followed_by(parser, TOKEN_LPAREN)) {
            free(name);
            AstType** generic_args = NULL;
            size_t generic_count = 0;

            if (!parse_generic_args(parser, &generic_args, &generic_count)) {
                return NULL;
            }
            if (generic_count != 1) {
                parser_error(parser, "size_of expects exactly 1 type argument");
                for (size_t i = 0; i < generic_count; i++) ast_type_free(generic_args[i]);
                free(generic_args);
                return NULL;
            }
            if (!consume(parser, TOKEN_LPAREN, "Expected '(' after size_of<Type>") ||
                !consume(parser, TOKEN_RPAREN, "Expected ')' after size_of<Type>(")) {
                ast_type_free(generic_args[0]);
                free(generic_args);
                return NULL;
            }

            AstExpr* expr = new_expr(AST_EXPR_TYPE_INTRINSIC, line);
            if (!expr) {
                ast_type_free(generic_args[0]);
                free(generic_args);
                return NULL;
            }
            expr->type_intrinsic.kind = TYPE_INTRINSIC_SIZE_OF;
            expr->type_intrinsic.target_type = generic_args[0];
            free(generic_args);
            return expr;
        }

        if (!name)
            return NULL;

        if (looks_like_generic_followed_by(parser, TOKEN_LBRACE)) {
            AstType** generic_args = NULL;
            size_t generic_count = 0;

            if (!parse_generic_args(
                    parser,
                    &generic_args,
                    &generic_count
                )) {
                free(name);
                return NULL;
            }

            AstExpr* expr = parse_struct_initializer(
                parser,
                name,
                line
            );
            free(name);

            if (!expr) {
                for (size_t i = 0; i < generic_count; i++) {
                    ast_type_free(generic_args[i]);
                }
                free(generic_args);
                return NULL;
            }

            expr->struct_init.generic_args = generic_args;
            expr->struct_init.generic_count = generic_count;
            return expr;
        }

        if (looks_like_struct_initializer(parser)) {
            AstExpr* expr = parse_struct_initializer(
                parser,
                name,
                line
            );

            free(name);
            return expr;
        }

        AstExpr* expr = new_expr(AST_EXPR_IDENTIFIER, line);

        if (!expr) {
            free(name);
            return NULL;
        }
    
        expr->identifier = name;
        return expr;
    }

    if (match(parser, TOKEN_LPAREN)) {
        AstExpr* expr = parse_expression(parser);

        consume(parser, TOKEN_RPAREN,
                "Expected ')' after expression");

        return expr;
    }

    parser_error(parser, "Expected an expression");
    return NULL;
}

static AstExpr* parse_postfix(Parser* parser) {
    AstExpr* expr = parse_primary(parser);

    if (!expr) return NULL;

    for (;;) {

        AstType** call_generic_args = NULL;
        size_t call_generic_count = 0;

        if (looks_like_generic_followed_by(parser, TOKEN_LPAREN)) {
            if (!parse_generic_args(
                    parser,
                    &call_generic_args,
                    &call_generic_count
                )) {
                ast_expr_free(expr);
                return NULL;
            }
        }

        if (match(parser, TOKEN_LPAREN)) {
            AstExpr* call = new_expr(
                AST_EXPR_CALL, expr->location.line
            );

            if (!call) {
                ast_expr_free(expr);
                return NULL;
            }

            call->call.callee = expr;
            call->call.generic_args = call_generic_args;
            call->call.generic_count = call_generic_count;

            size_t capacity = 0;

            if (!check(parser, TOKEN_RPAREN)) {
                do {
                    AstExpr* argument = parse_expression(parser);

                    if (!argument) {
                        ast_expr_free(call);
                        return NULL;
                    }

                    if (call->call.argument_count == capacity) {
                        size_t next_capacity =
                            capacity == 0 ? 4 : capacity * 2;

                        AstExpr** items = realloc(
                            call->call.arguments,
                            next_capacity * sizeof(AstExpr*)
                        );

                        if (!items) {
                            ast_expr_free(argument);
                            ast_expr_free(call);
                            return NULL;
                        }

                        call->call.arguments = items;
                        capacity = next_capacity;
                    }

                    call->call.arguments[
                        call->call.argument_count++
                    ] = argument;

                } while (match(parser, TOKEN_COMMA));
            }

            if (!consume(parser, TOKEN_RPAREN,
                         "Expected ')' after arguments")) {
                ast_expr_free(call);
                return NULL;
            }

            expr = call;
            continue;
        }

        if (match(parser, TOKEN_DOT) ||
            match(parser, TOKEN_COLONCOLON)) {
            bool is_variant_access =
                parser->previous.type == TOKEN_COLONCOLON;

            if (!consume(parser, TOKEN_IDENT,
                         "Expected name after member access")) {
                ast_expr_free(expr);
                return NULL;
            }

            AstExpr* member = new_expr(
                AST_EXPR_MEMBER, expr->location.line
            );

            if (!member) {
                ast_expr_free(expr);
                return NULL;
            }

            member->member.object = expr;
            member->member.member_name =
                copy_token(parser->previous);
            member->member.is_variant_access =
                is_variant_access;

            expr = member;
            continue;
        }

        if (match(parser, TOKEN_LBRACKET)) {
            AstExpr* index = parse_expression(parser);

            if (!index ||
                !consume(parser, TOKEN_RBRACKET,
                         "Expected ']' after index")) {
                ast_expr_free(expr);
                ast_expr_free(index);
                return NULL;
            }

            AstExpr* node = new_expr(
                AST_EXPR_INDEX, expr->location.line
            );

            if (!node) {
                ast_expr_free(expr);
                ast_expr_free(index);
                return NULL;
            }

            node->index.object = expr;
            node->index.index = index;

            expr = node;
            continue;
        }

        if (match(parser, TOKEN_AS)) {
            AstType* target_type = parse_type(parser);
            if (!target_type) {
                ast_expr_free(expr);
                return NULL;
            }

            AstExpr* cast_expr = new_expr(
                AST_EXPR_CAST, expr->location.line
            );
            if (!cast_expr) {
                ast_expr_free(expr);
                ast_type_free(target_type);
                return NULL;
            }

            cast_expr->cast.expression = expr;
            cast_expr->cast.target_type = target_type;
            expr = cast_expr;
            continue;
        }


        break;
    }

    return expr;
}

static AstExpr* parse_unary(Parser* parser) {
    int line = parser->current.line;

    if (match(parser, TOKEN_MINUS) ||
        match(parser, TOKEN_BANG) ||
        match(parser, TOKEN_AMP) ||
        match(parser, TOKEN_STAR)) {

        TokenType op = parser->previous.type;

        AstExpr* operand = parse_unary(parser);

        if (!operand) {
            return NULL;
        }

        AstExpr* expr = new_expr(
            AST_EXPR_UNARY,
            line
        );

        if (!expr) {
            ast_expr_free(operand);
            return NULL;
        }

        switch (op) {
            case TOKEN_MINUS:
                expr->unary.op = AST_OP_NEGATE;
                break;

            case TOKEN_BANG:
                expr->unary.op = AST_OP_NOT;
                break;

            case TOKEN_AMP:
                expr->unary.op = AST_OP_ADDRESS_OF;
                break;

            case TOKEN_STAR:
                expr->unary.op = AST_OP_DEREFERENCE;
                break;

            default:
                ast_expr_free(operand);
                ast_expr_free(expr);
                return NULL;
        }

        expr->unary.operand = operand;

        return expr;
    }

    return parse_postfix(parser);
}

static AstExpr* parse_binary(Parser* parser, int min_precedence) {
    AstExpr* left = parse_unary(parser);

    if (!left) return NULL;

    while (precedence(parser->current.type) >= min_precedence) {
        TokenType op = parser->current.type;
        int prec = precedence(op);
        int line = parser->current.line;

        advance_token(parser);

        bool right_associative = prec == 1;

        AstExpr* right = parse_binary(
            parser,
            prec + (right_associative ? 0 : 1)
        );

        if (!right) {
            ast_expr_free(left);
            return NULL;
        }

        if (op == TOKEN_DOTDOT) {
            AstExpr* range_expr = new_expr(AST_EXPR_RANGE, line);

            if (!range_expr) {
                ast_expr_free(left);
                ast_expr_free(right);
                return NULL;
            }

            range_expr->range.start = left;
            range_expr->range.end = right;
            left = range_expr;
            continue;
        }

        AstExpr* expr = new_expr(
            prec == 1 ? AST_EXPR_ASSIGN : AST_EXPR_BINARY,
            line
        );

        if (!expr) {
            ast_expr_free(left);
            ast_expr_free(right);
            return NULL;
        }

        expr->binary.op = token_operator(op);
        expr->binary.left = left;
        expr->binary.right = right;

        left = expr;
    }

    return left;
}

static AstExpr* parse_expression(Parser* parser) {
    return parse_binary(parser, 1);
}

/* =====================================================
   Statements
   ===================================================== */

static AstStmt* parse_block(Parser* parser) {
    int line = parser->previous.line;

    AstStmt* block = new_stmt(AST_STMT_BLOCK, line);

    if (!block) return NULL;

    AstStmtList** tail = &block->block.statements;

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        AstStmt* statement = parse_statement(parser);

        if (!statement) {
            synchronize(parser);

            if (parser->had_error) {
                ast_stmt_free(block);
                return NULL;
            }

            continue;
        }

        AstStmtList* item = calloc(1, sizeof(AstStmtList));

        if (!item) {
            ast_stmt_free(statement);
            ast_stmt_free(block);
            return NULL;
        }

        item->statement = statement;
        *tail = item;
        tail = &item->next;
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after block")) {
        ast_stmt_free(block);
        return NULL;
    }

    return block;
}


static AstStmt* parse_match(Parser* parser, int line) {
    AstStmt* stmt = new_stmt(AST_STMT_MATCH, line);

    if (!stmt) return NULL;

    stmt->match_stmt.value = parse_expression(parser);

    if (!stmt->match_stmt.value ||
        !consume(parser, TOKEN_LBRACE,
                 "Expected '{' after match value")) {
        ast_stmt_free(stmt);
        return NULL;
    }

    AstMatchArm** tail = &stmt->match_stmt.arms;

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        AstMatchArm* arm = calloc(1, sizeof(AstMatchArm));

        if (!arm) {
            ast_stmt_free(stmt);
            return NULL;
        }

        if (match(parser, TOKEN_UNDERSCORE)) {
            arm->is_wildcard = true;
            arm->pattern = NULL;
        } else {
            arm->pattern = parse_expression(parser);

            if (!arm->pattern) {
                free(arm);
                ast_stmt_free(stmt);
                return NULL;
            }
        }

        if (!consume(parser, TOKEN_ARROW,
                     "Expected '=>' after match pattern")) {
            ast_expr_free(arm->pattern);
            free(arm);
            ast_stmt_free(stmt);
            return NULL;
        }

        arm->body = parse_statement(parser);

        if (!arm->body) {
            ast_expr_free(arm->pattern);
            free(arm);
            ast_stmt_free(stmt);
            return NULL;
        }

        *tail = arm;
        tail = &arm->next;

        if (match(parser, TOKEN_COMMA)) {
            continue;
        }

        if (!check(parser, TOKEN_RBRACE)) {
            parser_error(parser,
                         "Expected ',' or '}' after match arm");
            ast_stmt_free(stmt);
            return NULL;
        }
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after match arms")) {
        ast_stmt_free(stmt);
        return NULL;
    }

    return stmt;
}

static AstStmt* parse_statement(Parser* parser) {
    int line = parser->current.line;

    if (match(parser, TOKEN_LBRACE))
        return parse_block(parser);

    if (match(parser, TOKEN_MATCH))
        return parse_match(parser, line);

    if (match(parser, TOKEN_LET) ||
        match(parser, TOKEN_CONST)) {
        bool is_const = parser->previous.type == TOKEN_CONST;

        AstStmt* stmt = new_stmt(
            is_const ? AST_STMT_CONST : AST_STMT_LET,
            line
        );

        if (!stmt) return NULL;

        if (!consume(parser, TOKEN_IDENT,
                     "Expected variable name")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->variable.name = copy_token(parser->previous);

        if (match(parser, TOKEN_COLON)) {
            stmt->variable.type = parse_type(parser);

            if (!stmt->variable.type) {
                ast_stmt_free(stmt);
                return NULL;
            }
        }

        if (match(parser, TOKEN_EQ)) {
            stmt->variable.initializer =
                parse_expression(parser);

            if (!stmt->variable.initializer) {
                ast_stmt_free(stmt);
                return NULL;
            }
        } else if (stmt->variable.type == NULL) {
            parser_error(parser,
                         "Variable requires a type or initializer");
            ast_stmt_free(stmt);
            return NULL;
        }

        if (!consume(parser, TOKEN_SEMICOLON,
                     "Expected ';' after variable declaration")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        return stmt;
    }

    if (match(parser, TOKEN_BREAK)) {
        AstStmt* stmt = new_stmt(AST_STMT_BREAK, line);
        if (!stmt) return NULL;
        if (!consume(parser, TOKEN_SEMICOLON, "Expected ';' after 'break'")) {
            ast_stmt_free(stmt);
            return NULL;
        }
        return stmt;
    }

    if (match(parser, TOKEN_CONTINUE)) {
        AstStmt* stmt = new_stmt(AST_STMT_CONTINUE, line);
        if (!stmt) return NULL;
        if (!consume(parser, TOKEN_SEMICOLON, "Expected ';' after 'continue'")) {
            ast_stmt_free(stmt);
            return NULL;
        }
        return stmt;
    }

    if (match(parser, TOKEN_RETURN)) {
        AstStmt* stmt = new_stmt(AST_STMT_RETURN, line);

        if (!stmt) return NULL;

        if (!check(parser, TOKEN_SEMICOLON)) {
            stmt->return_stmt.value = parse_expression(parser);

            if (!stmt->return_stmt.value) {
                ast_stmt_free(stmt);
                return NULL;
            }
        }

        if (!consume(parser, TOKEN_SEMICOLON,
                     "Expected ';' after return")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        return stmt;
    }

    if (match(parser, TOKEN_IF)) {
        AstStmt* stmt = new_stmt(AST_STMT_IF, line);

        if (!stmt) return NULL;

        stmt->if_stmt.condition = parse_expression(parser);

        if (!stmt->if_stmt.condition ||
            !consume(parser, TOKEN_LBRACE,
                     "Expected '{' after if condition")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->if_stmt.then_branch = parse_block(parser);

        if (!stmt->if_stmt.then_branch) {
            ast_stmt_free(stmt);
            return NULL;
        }

        if (match(parser, TOKEN_ELSE)) {
            if (match(parser, TOKEN_IF)) {
                /* Nested else-if */
                parser->previous.type = TOKEN_IF;
                stmt->if_stmt.else_branch =
                    parse_statement(parser);
            } else if (match(parser, TOKEN_LBRACE)) {
                stmt->if_stmt.else_branch = parse_block(parser);
            } else {
                parser_error(parser,
                             "Expected if or '{' after else");
                ast_stmt_free(stmt);
                return NULL;
            }
        }

        return stmt;
    }

    if (match(parser, TOKEN_WHILE)) {
        AstStmt* stmt = new_stmt(AST_STMT_WHILE, line);

        if (!stmt) return NULL;

        stmt->while_stmt.condition = parse_expression(parser);

        if (!stmt->while_stmt.condition ||
            !consume(parser, TOKEN_LBRACE,
                     "Expected '{' after while condition")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->while_stmt.body = parse_block(parser);

        if (!stmt->while_stmt.body) {
            ast_stmt_free(stmt);
            return NULL;
        }

        return stmt;
    }

    if (match(parser, TOKEN_FOR)) {
        AstStmt* stmt = new_stmt(AST_STMT_FOR, line);

        if (!stmt) return NULL;

        if (!consume(parser, TOKEN_IDENT,
                     "Expected loop variable")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->for_stmt.variable = copy_token(parser->previous);

        if (!consume(parser, TOKEN_IN,
                     "Expected 'in' after loop variable")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->for_stmt.iterable = parse_expression(parser);

        if (!stmt->for_stmt.iterable ||
            !consume(parser, TOKEN_LBRACE,
                     "Expected '{' after iterable")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->for_stmt.body = parse_block(parser);

        if (!stmt->for_stmt.body) {
            ast_stmt_free(stmt);
            return NULL;
        }

        return stmt;
    }

    if (match(parser, TOKEN_UNSAFE)) {
        AstStmt* stmt = new_stmt(AST_STMT_UNSAFE, line);

        if (!stmt) return NULL;

        if (!consume(parser, TOKEN_LBRACE,
                     "Expected '{' after unsafe")) {
            ast_stmt_free(stmt);
            return NULL;
        }

        stmt->unsafe_stmt.body = parse_block(parser);

        if (!stmt->unsafe_stmt.body) {
            ast_stmt_free(stmt);
            return NULL;
        }

        return stmt;
    }

    AstStmt* stmt = new_stmt(AST_STMT_EXPRESSION, line);

    if (!stmt) return NULL;

    stmt->expression_stmt.expression = parse_expression(parser);

    if (!stmt->expression_stmt.expression ||
        !consume(parser, TOKEN_SEMICOLON,
                 "Expected ';' after expression")) {
        ast_stmt_free(stmt);
        return NULL;
    }

    return stmt;
}

/* =====================================================
   Function declarations
   ===================================================== */

static AstDecl* parse_function(
    Parser* parser,
    bool is_external,
    char* abi_name
) {
    AstDecl* decl = new_decl(AST_DECL_FUNCTION);

    if (!decl) return NULL;

    AstFunction* function = &decl->function;

    function->is_external = is_external;
    function->abi_name = abi_name;

    function->location.line = parser->previous.line;

    if (!consume(parser, TOKEN_IDENT,
                 "Expected function name"))
        goto error;

    function->name = copy_token(parser->previous);

    if (check(parser, TOKEN_LT)) {
        function->generic_params = parse_generic_params(parser);
        if (parser->had_error) {
            goto error;
        }
    }

    if (!consume(parser, TOKEN_LPAREN,
                 "Expected '(' after function name"))
        goto error;

    AstParameter** tail = &function->parameters;

    if (!check(parser, TOKEN_RPAREN)) {
        do {
            if (!consume(parser, TOKEN_IDENT,
                         "Expected parameter name"))
                goto error;

            AstParameter* parameter =
                calloc(1, sizeof(AstParameter));

            if (!parameter) goto error;

            parameter->name = copy_token(parser->previous);

            if (!consume(parser, TOKEN_COLON,
                         "Expected ':' after parameter name")) {
                free(parameter->name);
                free(parameter);
                goto error;
            }

            parameter->type = parse_type(parser);

            if (!parameter->type) {
                free(parameter->name);
                free(parameter);
                goto error;
            }

            *tail = parameter;
            tail = &parameter->next;

        } while (match(parser, TOKEN_COMMA));
    }

    if (!consume(parser, TOKEN_RPAREN,
                 "Expected ')' after parameters"))
        goto error;

    if (match(parser, TOKEN_COLONCOLON)) {
        function->return_type = parse_type(parser);

        if (!function->return_type)
            goto error;
    }

    if (function->is_external) {

        if (!consume(
                parser,
                TOKEN_SEMICOLON,
                "Expected ';' after external function declaration"
            )) {
            goto error;
        }

    } else {

        if (!consume(
                parser,
                TOKEN_LBRACE,
                "Expected '{' before function body"
            )) {
            goto error;
        }

        function->body = parse_block(parser);

        if (!function->body)
            goto error;
    }

    return decl;

error:
    ast_decl_free(decl);
    return NULL;
}


/* =====================================================
   Struct declarations
   ===================================================== */

static AstDecl* parse_struct(Parser* parser) {
    AstDecl* decl = new_decl(AST_DECL_STRUCT);

    if (!decl)
        return NULL;

    AstStruct* structure = &decl->structure;
    structure->location.line = parser->previous.line;

    if (!consume(parser, TOKEN_IDENT,
                 "Expected struct name"))
        goto error;

    structure->name = copy_token(parser->previous);

    if (check(parser, TOKEN_LT)) {
        structure->generic_params = parse_generic_params(parser);
        if (parser->had_error) {
            goto error;
        }
    }

    if (!consume(parser, TOKEN_LBRACE,
                 "Expected '{' after struct name"))
        goto error;

    AstField** tail = &structure->fields;

    if (check(parser, TOKEN_RBRACE)) {
        parser_error(
            parser,
            "Struct must contain at least one field"
        );
        goto error;
    }

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        if (!consume(parser, TOKEN_IDENT,
                     "Expected struct field name"))
            goto error;

        AstField* field = calloc(1, sizeof(AstField));

        if (!field)
            goto error;

        field->name = copy_token(parser->previous);

        if (!field->name) {
            free(field);
            goto error;
        }

        if (!consume(parser, TOKEN_COLON,
                     "Expected ':' after field name")) {
            free(field->name);
            free(field);
            goto error;
        }

        field->type = parse_type(parser);

        if (!field->type) {
            free(field->name);
            free(field);
            goto error;
        }

        *tail = field;
        tail = &field->next;

        if (match(parser, TOKEN_COMMA)) {
            if (check(parser, TOKEN_RBRACE))
                break;

            continue;
        }

        if (!check(parser, TOKEN_RBRACE)) {
            parser_error(
                parser,
                "Expected ',' or '}' after struct field"
            );
            goto error;
        }

        break;
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after struct fields"))
        goto error;

    return decl;

error:
    ast_decl_free(decl);
    return NULL;
}


/* =====================================================
   Enum declarations
   ===================================================== */

static AstDecl* parse_enum(Parser* parser) {
    AstDecl* decl = new_decl(AST_DECL_ENUM);

    if (!decl) return NULL;

    AstEnum* enumeration = &decl->enumeration;
    enumeration->location.line = parser->previous.line;

    if (!consume(parser, TOKEN_IDENT,
                 "Expected enum name"))
        goto error;

    enumeration->name = copy_token(parser->previous);

    if (!consume(parser, TOKEN_LBRACE,
                 "Expected '{' after enum name"))
        goto error;

    AstEnumVariant** tail = &enumeration->variants;

    if (check(parser, TOKEN_RBRACE)) {
        parser_error(parser, "Enum must contain at least one variant");
        goto error;
    }

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        if (!consume(parser, TOKEN_IDENT,
                     "Expected enum variant name"))
            goto error;

        AstEnumVariant* variant =
            calloc(1, sizeof(AstEnumVariant));

        if (!variant)
            goto error;

        variant->name = copy_token(parser->previous);

        if (!variant->name) {
            free(variant);
            goto error;
        }

        if (check(parser, TOKEN_LPAREN)) {
            free(variant->name);
            free(variant);
            parser_error(
                parser,
                "Payload enum variants are not supported yet"
            );
            goto error;
        }

        *tail = variant;
        tail = &variant->next;

        if (match(parser, TOKEN_COMMA)) {
            if (check(parser, TOKEN_RBRACE))
                break;

            continue;
        }

        if (!check(parser, TOKEN_RBRACE)) {
            parser_error(
                parser,
                "Expected ',' or '}' after enum variant"
            );
            goto error;
        }

        break;
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after enum variants"))
        goto error;

    return decl;

error:
    ast_decl_free(decl);
    return NULL;
}

/* =====================================================
   Unit attributes
   ===================================================== */

static void parse_attribute(Parser* parser, AstUnit* unit) {
    if (!consume(parser, TOKEN_IDENT,
                 "Expected attribute name"))
        return;

    Token attribute = parser->previous;

    if (!consume(parser, TOKEN_LPAREN,
                 "Expected '(' after attribute name"))
        return;

    if (attribute.length == 6 &&
        memcmp(attribute.start, "target", 6) == 0) {

        if (!check(parser, TOKEN_IDENT)) {
            parser_error(parser, "Expected target name");
            return;
        }

        Token target = parser->current;

        if (target.length == 6 &&
            memcmp(target.start, "native", 6) == 0)
            unit->target = AST_TARGET_NATIVE;
        else if (target.length == 3 &&
                 memcmp(target.start, "jvm", 3) == 0)
            unit->target = AST_TARGET_JVM;
        else if (target.length == 6 &&
                 memcmp(target.start, "dotnet", 6) == 0)
            unit->target = AST_TARGET_DOTNET;
        else if (target.length == 6 &&
                 memcmp(target.start, "python", 6) == 0)
            unit->target = AST_TARGET_PYTHON;
        else if (target.length == 4 &&
                 memcmp(target.start, "wasm", 4) == 0)
            unit->target = AST_TARGET_WASM;
        else
            parser_error(parser, "Unknown compilation target");

        advance_token(parser);
    }
    else if (attribute.length == 4 &&
             memcmp(attribute.start, "mode", 4) == 0) {

        while (!check(parser, TOKEN_RPAREN) &&
               !is_at_end(parser)) {

            Token mode = parser->current;

            if (mode.type == TOKEN_UNSAFE) {
                unit->unsafe_mode = true;
            }
            else if (mode.type == TOKEN_IDENT &&
                     mode.length == 12 &&
                     memcmp(mode.start, "static_types", 12) == 0) {
                unit->type_mode = AST_TYPES_STATIC;
            }
            else if (mode.type == TOKEN_IDENT &&
                     mode.length == 13 &&
                     memcmp(mode.start, "dynamic_types", 13) == 0) {
                unit->type_mode = AST_TYPES_DYNAMIC;
            }
            else if (mode.type == TOKEN_IDENT &&
                     mode.length == 2 &&
                     memcmp(mode.start, "gc", 2) == 0) {
                unit->memory_mode = AST_MEMORY_GC;
            }
            else if (mode.type == TOKEN_IDENT &&
                     mode.length == 8 &&
                     memcmp(mode.start, "ownership", 8) == 0) {
                unit->memory_mode = AST_MEMORY_OWNERSHIP;
            }
            else if (mode.type == TOKEN_IDENT &&
                     mode.length == 5 &&
                     memcmp(mode.start, "no_gc", 5) == 0) {
                unit->memory_mode = AST_MEMORY_NO_GC;
            }
            else {
                parser_error(parser, "Unknown mode attribute");
            }

            advance_token(parser);

            if (!match(parser, TOKEN_COMMA))
                break;
        }
    }
    else {
        parser_error(parser, "Unknown unit attribute");
        return;
    }

    consume(parser, TOKEN_RPAREN,
            "Expected ')' after attribute");
}

/* =====================================================
   Unit declaration
   ===================================================== */

static AstUnit* parse_unit(Parser* parser) {
    AstUnit* unit = calloc(1, sizeof(AstUnit));

    if (!unit) return NULL;

    unit->location.line = parser->previous.line;

    if (!consume(parser, TOKEN_IDENT, "Expected unit name"))
        goto error;

    unit->name = copy_token(parser->previous);

    while (match(parser, TOKEN_AT)) {
        parse_attribute(parser, unit);

        if (parser->had_error)
            goto error;
    }

    if (!consume(parser, TOKEN_LBRACE,
                 "Expected '{' before unit body"))
        goto error;

    AstDecl** tail = &unit->declarations;

    while (!check(parser, TOKEN_RBRACE) && !is_at_end(parser)) {
        AstDecl* declaration = NULL;

        if (match(parser, TOKEN_EXTERN)) {

            if (!consume(
                    parser,
                    TOKEN_STRING_LIT,
                    "Expected ABI name after 'extern'"
                )) {
                goto error;
            }

            Token abi_token = parser->previous;

            if (abi_token.length != 3 ||
                memcmp(abi_token.start, "\"C\"", 3) != 0) {

                parser_error(
                    parser,
                    "Unsupported ABI. Currently only \"C\" is supported"
                );

                goto error;
            }

            char* abi_name = malloc(2);

            if (!abi_name)
                goto error;

            memcpy(abi_name, "C", 2);

            if (!consume(
                    parser,
                    TOKEN_DEFINE,
                    "Expected 'define' after extern ABI"
                )) {
                free(abi_name);
                goto error;
            }

            declaration = parse_function(
                parser,
                true,
                abi_name
            );
        }
        else if (match(parser, TOKEN_DEFINE)) {
            declaration = parse_function(
                parser,
                false,
                NULL
            );
        }
        else if (match(parser, TOKEN_STRUCT)) {
            declaration = parse_struct(parser);
        }
        else if (match(parser, TOKEN_ENUM)) {
            declaration = parse_enum(parser);
        }
        else {
            parser_error(parser,
                         "Unsupported declaration in this parser version");
            goto error;
        }

        if (!declaration)
            goto error;

        *tail = declaration;
        tail = &declaration->next;
    }

    if (!consume(parser, TOKEN_RBRACE,
                 "Expected '}' after unit body"))
        goto error;

    return unit;

error:
    ast_unit_free(unit);
    return NULL;
}

/* =====================================================
   Parser public API
   ===================================================== */

void parser_init(Parser* parser, const char* source) {
    memset(parser, 0, sizeof(*parser));

    lexer_init(&parser->lexer, source);
    advance_token(parser);
}

AstProgram* parser_parse(Parser* parser) {
    AstProgram* program = ast_program_new();

    if (!program) return NULL;

    AstUnit** tail = &program->units;

    while (!is_at_end(parser)) {
        if (!match(parser, TOKEN_UNIT)) {
            parser_error(parser, "Expected 'unit'");
            ast_program_free(program);
            return NULL;
        }

        AstUnit* unit = parse_unit(parser);

        if (!unit || parser->had_error) {
            ast_unit_free(unit);
            ast_program_free(program);
            return NULL;
        }

        *tail = unit;
        tail = &unit->next;
    }

    return program;
}

void parser_destroy(Parser* parser) {
    (void)parser;
}

bool parser_has_error(const Parser* parser) {
    return parser->had_error;
}

size_t parser_error_count(const Parser* parser) {
    return parser->error_count;
}
