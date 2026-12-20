#include "lexer.h"
#include <string.h>
#include <ctype.h>
#include <stdio.h>

void lexer_init(Lexer* lexer, const char* source) {
    lexer->source  = source;
    lexer->start   = source;
    lexer->current = source;
    lexer->line    = 1;
}

/* ===== Internal Helpers ===== */

static int is_at_end(Lexer* lexer) {
    return *lexer->current == '\0';
}

static char advance(Lexer* lexer) {
    lexer->current++;
    return lexer->current[-1];
}

static char peek(Lexer* lexer) {
    return *lexer->current;
}

static char peek_next(Lexer* lexer) {
    if (is_at_end(lexer)) return '\0';
    return lexer->current[1];
}

/* Advance and return 1 if current char matches expected; otherwise return 0. */
static int match(Lexer* lexer, char expected) {
    if (is_at_end(lexer)) return 0;
    if (*lexer->current != expected) return 0;
    lexer->current++;
    return 1;
}

static Token make_token(Lexer* lexer, TokenType type) {
    Token token;
    token.type   = type;
    token.start  = lexer->start;
    token.length = (int)(lexer->current - lexer->start);
    token.line   = lexer->line;
    return token;
}

static Token error_token(Lexer* lexer, const char* message) {
    Token token;
    token.type   = TOKEN_ERROR;
    token.start  = message;
    token.length = (int)strlen(message);
    token.line   = lexer->line;
    return token;
}

/* Skip whitespace and comments */
static void skip_whitespace_and_comments(Lexer* lexer) {
    for (;;) {
        char c = peek(lexer);
        switch (c) {
            case ' ':
            case '\r':
            case '\t':
                advance(lexer);
                break;
            case '\n':
                lexer->line++;
                advance(lexer);
                break;
            case '/':
                if (peek_next(lexer) == '/') {
                    while (peek(lexer) != '\n' && !is_at_end(lexer)) advance(lexer);
                } else if (peek_next(lexer) == '*') {
                    advance(lexer); advance(lexer);
                    while (!(peek(lexer) == '*' && peek_next(lexer) == '/') && !is_at_end(lexer)) {
                        if (peek(lexer) == '\n') lexer->line++;
                        advance(lexer);
                    }
                    if (!is_at_end(lexer)) { advance(lexer); advance(lexer); }
                } else {
                    return;
                }
                break;
            default:
                return;
        }
    }
}

/* ===== Keywords and Built-in Types ===== */

typedef struct {
    const char* word;
    TokenType   type;
} Keyword;

static const Keyword keywords[] = {
    {"unit",    TOKEN_UNIT},
    {"define",  TOKEN_DEFINE},
    {"extern",  TOKEN_EXTERN},
    {"let",     TOKEN_LET},
    {"if",      TOKEN_IF},
    {"else",    TOKEN_ELSE},
    {"for",     TOKEN_FOR},
    {"in",      TOKEN_IN},
    {"while",   TOKEN_WHILE},
    {"break",    TOKEN_BREAK},
    {"continue", TOKEN_CONTINUE},
    {"match",   TOKEN_MATCH},
    {"return",  TOKEN_RETURN},
    {"struct",  TOKEN_STRUCT},
    {"enum",    TOKEN_ENUM},
    {"unsafe",  TOKEN_UNSAFE},
    {"bind",    TOKEN_BIND},
    {"as",      TOKEN_AS},
    {"const",   TOKEN_CONST},
    {"true",    TOKEN_TRUE},
    {"false",   TOKEN_FALSE},
    {"i8",      TOKEN_TYPE_I8},
    {"i16",     TOKEN_TYPE_I16},
    {"i32",     TOKEN_TYPE_I32},
    {"i64",     TOKEN_TYPE_I64},
    {"u8",      TOKEN_TYPE_U8},
    {"u16",     TOKEN_TYPE_U16},
    {"u32",     TOKEN_TYPE_U32},
    {"u64",     TOKEN_TYPE_U64},
    {"f32",     TOKEN_TYPE_F32},
    {"f64",     TOKEN_TYPE_F64},
    {"bool",    TOKEN_TYPE_BOOL},
    {"char",    TOKEN_TYPE_CHAR},
    {"any",     TOKEN_TYPE_ANY},
    {NULL, 0}
};

static TokenType ident_type(const char* start, int length) {
    for (int i = 0; keywords[i].word != NULL; i++) {
        size_t klen = strlen(keywords[i].word);
        if ((int)klen == length && memcmp(start, keywords[i].word, length) == 0) {
            return keywords[i].type;
        }
    }
    return TOKEN_IDENT;
}

/* ===== Compound Token Scanners ===== */

static Token read_identifier(Lexer* lexer) {
    while (isalnum((unsigned char)peek(lexer)) || peek(lexer) == '_') {
        advance(lexer);
    }
    int length = (int)(lexer->current - lexer->start);
    TokenType type = ident_type(lexer->start, length);

    // Standalone "_" is treated as wildcard rather than an identifier
    if (type == TOKEN_IDENT && length == 1 && lexer->start[0] == '_') {
        type = TOKEN_UNDERSCORE;
    }
    return make_token(lexer, type);
}

static Token read_number(Lexer* lexer) {
    TokenType type = TOKEN_INT_LIT;
    while (isdigit((unsigned char)peek(lexer))) advance(lexer);

    // Decimal point, avoiding ".." range operator
    if (peek(lexer) == '.' && peek_next(lexer) != '.' && isdigit((unsigned char)peek_next(lexer))) {
        type = TOKEN_FLOAT_LIT;
        advance(lexer);
        while (isdigit((unsigned char)peek(lexer))) advance(lexer);
    }
    return make_token(lexer, type);
}

static Token read_string(Lexer* lexer) {
    while (peek(lexer) != '"' && !is_at_end(lexer)) {
        if (peek(lexer) == '\n') lexer->line++;
        advance(lexer);
    }
    if (is_at_end(lexer)) {
        return error_token(lexer, "Unterminated string literal");
    }
    advance(lexer);
    return make_token(lexer, TOKEN_STRING_LIT);
}

static Token read_char(Lexer* lexer) {
    if (is_at_end(lexer) || peek(lexer) == '\'') {
        return error_token(
            lexer,
            "Empty character literal"
        );
    }

    if (peek(lexer) == '\n' || peek(lexer) == '\r') {
        return error_token(
            lexer,
            "Newline is not allowed in character literal"
        );
    }

    if (peek(lexer) == '\\') {
        advance(lexer);

        if (is_at_end(lexer)) {
            return error_token(
                lexer,
                "Unterminated character escape"
            );
        }

        char escape = advance(lexer);

        switch (escape) {
            case 'n':
            case 'r':
            case 't':
            case '0':
            case '\\':
            case '\'':
            case '"':
                break;

            default:
                return error_token(
                    lexer,
                    "Invalid character escape"
                );
        }
    } else {
        advance(lexer);
    }

    if (peek(lexer) != '\'') {
        while (!is_at_end(lexer) &&
               peek(lexer) != '\'' &&
               peek(lexer) != '\n') {
            advance(lexer);
        }

        if (peek(lexer) == '\'')
            advance(lexer);

        return error_token(
            lexer,
            "Character literal must contain exactly one character"
        );
    }

    advance(lexer);

    return make_token(lexer, TOKEN_CHAR_LIT);
}

/* ===== Main Tokenizer Entry ===== */

Token lexer_next_token(Lexer* lexer) {
    skip_whitespace_and_comments(lexer);
    lexer->start = lexer->current;

    if (is_at_end(lexer)) return make_token(lexer, TOKEN_EOF);

    char c = advance(lexer);

    if (isalpha((unsigned char)c) || c == '_') return read_identifier(lexer);
    if (isdigit((unsigned char)c))              return read_number(lexer);

    switch (c) {
        case '"': return read_string(lexer);
        case '\'': return read_char(lexer);

        case '(': return make_token(lexer, TOKEN_LPAREN);
        case ')': return make_token(lexer, TOKEN_RPAREN);
        case '{': return make_token(lexer, TOKEN_LBRACE);
        case '}': return make_token(lexer, TOKEN_RBRACE);
        case '[': return make_token(lexer, TOKEN_LBRACKET);
        case ']': return make_token(lexer, TOKEN_RBRACKET);
        case ',': return make_token(lexer, TOKEN_COMMA);
        case ';': return make_token(lexer, TOKEN_SEMICOLON);
        case '@': return make_token(lexer, TOKEN_AT);

        case '.':
            if (match(lexer, '.')) return make_token(lexer, TOKEN_DOTDOT);
            return make_token(lexer, TOKEN_DOT);

        case ':':
            if (match(lexer, ':')) return make_token(lexer, TOKEN_COLONCOLON);
            return make_token(lexer, TOKEN_COLON);

        case '+':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_PLUSEQ);
            return make_token(lexer, TOKEN_PLUS);

        case '-':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_MINUSEQ);
            return make_token(lexer, TOKEN_MINUS);

        case '*':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_STAREQ);
            return make_token(lexer, TOKEN_STAR);

        case '/':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_SLASHEQ);
            return make_token(lexer, TOKEN_SLASH);

        case '%':
            return make_token(lexer, TOKEN_PERCENT);

        case '=':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_EQEQ);
            if (match(lexer, '>')) return make_token(lexer, TOKEN_ARROW); // =>
            return make_token(lexer, TOKEN_EQ);

        case '!':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_BANGEQ);
            return make_token(lexer, TOKEN_BANG);

        case '<':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_LTEQ);
            return make_token(lexer, TOKEN_LT);

        case '>':
            if (match(lexer, '=')) return make_token(lexer, TOKEN_GTEQ);
            return make_token(lexer, TOKEN_GT);

        case '&':
            if (match(lexer, '&')) return make_token(lexer, TOKEN_AMPAMP);
            return make_token(lexer, TOKEN_AMP);

        case '|':
            if (match(lexer, '|')) return make_token(lexer, TOKEN_PIPEPIPE);
            return make_token(lexer, TOKEN_PIPE);
    }

    return error_token(lexer, "Unexpected character");
}

/* ===== Human-Readable Token Names ===== */

const char* token_type_name(TokenType type) {
    switch (type) {
        case TOKEN_UNIT: return "UNIT";
        case TOKEN_DEFINE: return "DEFINE";
        case TOKEN_LET: return "LET";
        case TOKEN_IF: return "IF";
        case TOKEN_ELSE: return "ELSE";
        case TOKEN_FOR: return "FOR";
        case TOKEN_IN: return "IN";
        case TOKEN_WHILE: return "WHILE";
        case TOKEN_BREAK: return "BREAK";
        case TOKEN_CONTINUE: return "CONTINUE";
        case TOKEN_MATCH: return "MATCH";
        case TOKEN_RETURN: return "RETURN";
        case TOKEN_STRUCT: return "STRUCT";
        case TOKEN_ENUM: return "ENUM";
        case TOKEN_UNSAFE: return "UNSAFE";
        case TOKEN_BIND: return "BIND";
        case TOKEN_AS: return "AS";
        case TOKEN_CONST: return "CONST";
        case TOKEN_TRUE: return "TRUE";
        case TOKEN_FALSE: return "FALSE";
        case TOKEN_TYPE_I8: return "TYPE_I8";
        case TOKEN_TYPE_I16: return "TYPE_I16";
        case TOKEN_TYPE_I32: return "TYPE_I32";
        case TOKEN_TYPE_I64: return "TYPE_I64";
        case TOKEN_TYPE_U8: return "TYPE_U8";
        case TOKEN_TYPE_U16: return "TYPE_U16";
        case TOKEN_TYPE_U32: return "TYPE_U32";
        case TOKEN_TYPE_U64: return "TYPE_U64";
        case TOKEN_TYPE_F32: return "TYPE_F32";
        case TOKEN_TYPE_F64: return "TYPE_F64";
        case TOKEN_TYPE_BOOL: return "TYPE_BOOL";
        case TOKEN_TYPE_CHAR: return "TYPE_CHAR";
        case TOKEN_TYPE_ANY: return "TYPE_ANY";
        case TOKEN_IDENT: return "IDENT";
        case TOKEN_INT_LIT: return "INT_LIT";
        case TOKEN_FLOAT_LIT: return "FLOAT_LIT";
        case TOKEN_STRING_LIT: return "STRING_LIT";
        case TOKEN_CHAR_LIT: return "CHAR_LIT";
        case TOKEN_PLUS: return "PLUS";
        case TOKEN_MINUS: return "MINUS";
        case TOKEN_STAR: return "STAR";
        case TOKEN_SLASH: return "SLASH";
        case TOKEN_PERCENT: return "PERCENT";
        case TOKEN_EQ: return "EQ";
        case TOKEN_EQEQ: return "EQEQ";
        case TOKEN_BANG: return "BANG";
        case TOKEN_BANGEQ: return "BANGEQ";
        case TOKEN_LT: return "LT";
        case TOKEN_LTEQ: return "LTEQ";
        case TOKEN_GT: return "GT";
        case TOKEN_GTEQ: return "GTEQ";
        case TOKEN_AMP: return "AMP";
        case TOKEN_AMPAMP: return "AMPAMP";
        case TOKEN_PIPE: return "PIPE";
        case TOKEN_PIPEPIPE: return "PIPEPIPE";
        case TOKEN_PLUSEQ: return "PLUSEQ";
        case TOKEN_MINUSEQ: return "MINUSEQ";
        case TOKEN_STAREQ: return "STAREQ";
        case TOKEN_SLASHEQ: return "SLASHEQ";
        case TOKEN_LBRACE: return "LBRACE";
        case TOKEN_RBRACE: return "RBRACE";
        case TOKEN_LPAREN: return "LPAREN";
        case TOKEN_RPAREN: return "RPAREN";
        case TOKEN_LBRACKET: return "LBRACKET";
        case TOKEN_RBRACKET: return "RBRACKET";
        case TOKEN_COLON: return "COLON";
        case TOKEN_COLONCOLON: return "COLONCOLON";
        case TOKEN_COMMA: return "COMMA";
        case TOKEN_SEMICOLON: return "SEMICOLON";
        case TOKEN_DOT: return "DOT";
        case TOKEN_DOTDOT: return "DOTDOT";
        case TOKEN_ARROW: return "ARROW";
        case TOKEN_AT: return "AT";
        case TOKEN_UNDERSCORE: return "UNDERSCORE";
        case TOKEN_EOF: return "EOF";
        case TOKEN_ERROR: return "ERROR";
        default: return "UNKNOWN";
    }
}
