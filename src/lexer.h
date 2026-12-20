#ifndef MIXALL_LEXER_H
#define MIXALL_LEXER_H

#include "token.h"

typedef struct {
    const char* source;
    const char* start;
    const char* current;
    int line;
} Lexer;

void  lexer_init(Lexer* lexer, const char* source);
Token lexer_next_token(Lexer* lexer);

// Human-readable token name for printing, testing, and diagnostics
const char* token_type_name(TokenType type);

#endif
