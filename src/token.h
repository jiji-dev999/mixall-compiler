#ifndef MIXALL_TOKEN_H
#define MIXALL_TOKEN_H

typedef enum {
    // Keywords
    TOKEN_UNIT,       // unit
    TOKEN_DEFINE,     // define
    TOKEN_EXTERN,     // extern
    TOKEN_LET,        // let
    TOKEN_IF,         // if
    TOKEN_ELSE,       // else
    TOKEN_FOR,        // for
    TOKEN_IN,
    TOKEN_WHILE,      // while
    TOKEN_BREAK,      // break
    TOKEN_CONTINUE,   // continue
    TOKEN_MATCH,      // match
    TOKEN_RETURN,     // return
    TOKEN_STRUCT,     // struct
    TOKEN_ENUM,       // enum
    TOKEN_UNSAFE,     // unsafe
    TOKEN_BIND,       // bind
    TOKEN_AS,
    TOKEN_CONST,      // const
    TOKEN_TRUE,       // true
    TOKEN_FALSE,      // false

    // Primitive types
    TOKEN_TYPE_I8, TOKEN_TYPE_I16, TOKEN_TYPE_I32, TOKEN_TYPE_I64,
    TOKEN_TYPE_U8, TOKEN_TYPE_U16, TOKEN_TYPE_U32, TOKEN_TYPE_U64,
    TOKEN_TYPE_F32, TOKEN_TYPE_F64,
    TOKEN_TYPE_BOOL, TOKEN_TYPE_CHAR, TOKEN_TYPE_ANY,

    // Literals and identifiers
    TOKEN_IDENT,
    TOKEN_INT_LIT,
    TOKEN_FLOAT_LIT,
    TOKEN_STRING_LIT,
    TOKEN_CHAR_LIT,

    // Operators
    TOKEN_PLUS, TOKEN_MINUS, TOKEN_STAR, TOKEN_SLASH, TOKEN_PERCENT,
    TOKEN_EQ, TOKEN_EQEQ, TOKEN_BANG, TOKEN_BANGEQ,
    TOKEN_LT, TOKEN_LTEQ, TOKEN_GT, TOKEN_GTEQ,
    TOKEN_AMP, TOKEN_AMPAMP,          // &  &&
    TOKEN_PIPE, TOKEN_PIPEPIPE,       // |  ||
    TOKEN_PLUSEQ, TOKEN_MINUSEQ, TOKEN_STAREQ, TOKEN_SLASHEQ,

    // Delimiters and punctuation
    TOKEN_LBRACE, TOKEN_RBRACE,       // { }
    TOKEN_LPAREN, TOKEN_RPAREN,       // ( )
    TOKEN_LBRACKET, TOKEN_RBRACKET,   // [ ]
    TOKEN_COLON, TOKEN_COLONCOLON,    // :  ::
    TOKEN_COMMA, TOKEN_SEMICOLON, TOKEN_DOT,
    TOKEN_DOTDOT,                     // .. (range)
    TOKEN_ARROW,                      // =>
    TOKEN_AT,                         // @
    TOKEN_UNDERSCORE,                 // _ (wildcard)

    TOKEN_EOF,
    TOKEN_ERROR
} TokenType;

typedef struct {
    TokenType type;
    const char* start;  // Slice start in source buffer (zero-copy)
    int length;
    int line;
} Token;

#endif
