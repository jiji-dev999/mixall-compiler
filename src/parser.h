
#ifndef MIXALL_PARSER_H
#define MIXALL_PARSER_H

#include "lexer.h"
#include "ast.h"

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    Lexer lexer;

    Token current;
    Token previous;

    bool had_error;
    bool panic_mode;

    size_t error_count;
} Parser;

/* Initialize parser from source code */
void parser_init(Parser* parser, const char* source);

/* Parse complete source into AST */
AstProgram* parser_parse(Parser* parser);

/* Release parser resources */
void parser_destroy(Parser* parser);

/* Error information */
bool parser_has_error(const Parser* parser);

size_t parser_error_count(const Parser* parser);

#endif
