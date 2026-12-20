
#ifndef MIXALL_AST_H
#define MIXALL_AST_H

#include <stddef.h>
#include <stdbool.h>

/* =====================================================
   Forward declarations
   ===================================================== */

typedef struct AstProgram AstProgram;
typedef struct AstUnit AstUnit;
typedef struct AstDecl AstDecl;
typedef struct AstStmt AstStmt;
typedef struct AstExpr AstExpr;
typedef struct AstType AstType;
typedef struct AstStructInitField {
    char* name;
    AstExpr* value;
    struct AstStructInitField* next;
} AstStructInitField;

/* =====================================================
   Target system
   ===================================================== */

typedef enum {
    AST_TARGET_UNSPECIFIED,
    AST_TARGET_NATIVE,
    AST_TARGET_JVM,
    AST_TARGET_DOTNET,
    AST_TARGET_PYTHON,
    AST_TARGET_WASM
} AstTarget;

/* =====================================================
   Memory and type modes
   ===================================================== */

typedef enum {
    AST_MEMORY_UNSPECIFIED,
    AST_MEMORY_GC,
    AST_MEMORY_OWNERSHIP,
    AST_MEMORY_NO_GC
} AstMemoryMode;

typedef enum {
    AST_TYPES_UNSPECIFIED,
    AST_TYPES_STATIC,
    AST_TYPES_DYNAMIC
} AstTypeMode;

/* =====================================================
   Source location
   ===================================================== */

typedef struct {
    int line;
    int column;
} AstLocation;

/* =====================================================
   Type expressions
   ===================================================== */

typedef enum {
    AST_TYPE_NAMED,
    AST_TYPE_POINTER,
    AST_TYPE_ARRAY,
    AST_TYPE_GENERIC
} AstTypeKind;

typedef struct AstTypeParam {
    char* name;
    struct AstTypeParam* next;
} AstTypeParam;

struct AstType {
    AstTypeKind kind;
    AstLocation location;

    char* name;

    AstType* element_type;
    AstType** generic_args;
    size_t generic_count;

    size_t array_size;

    AstType* next;
};

/* =====================================================
   Expressions
   ===================================================== */

typedef enum {
    AST_EXPR_INTEGER,
    AST_EXPR_FLOAT,
    AST_EXPR_STRING,
    AST_EXPR_CHAR,
    AST_EXPR_BOOLEAN,
    AST_EXPR_IDENTIFIER,

    AST_EXPR_BINARY,
    AST_EXPR_UNARY,

    AST_EXPR_CALL,
    AST_EXPR_MEMBER,
    AST_EXPR_INDEX,
    AST_EXPR_RANGE,

    AST_EXPR_ARRAY,
    AST_EXPR_STRUCT_INIT,
    AST_EXPR_ASSIGN,
    AST_EXPR_CAST,
    AST_EXPR_TYPE_INTRINSIC
} AstExprKind;

typedef enum {
    AST_OP_ADD,
    AST_OP_SUB,
    AST_OP_MUL,
    AST_OP_DIV,
    AST_OP_MOD,

    AST_OP_EQUAL,
    AST_OP_NOT_EQUAL,
    AST_OP_LESS,
    AST_OP_LESS_EQUAL,
    AST_OP_GREATER,
    AST_OP_GREATER_EQUAL,

    AST_OP_LOGICAL_AND,
    AST_OP_LOGICAL_OR,

    AST_OP_BIT_AND,
    AST_OP_BIT_OR,

    AST_OP_NEGATE,
    AST_OP_NOT,

    AST_OP_ADDRESS_OF,
    AST_OP_DEREFERENCE,

    AST_OP_ASSIGN,
    AST_OP_ADD_ASSIGN,
    AST_OP_SUB_ASSIGN,
    AST_OP_MUL_ASSIGN,
    AST_OP_DIV_ASSIGN
} AstOperator;

typedef enum {
    TYPE_INTRINSIC_SIZE_OF
    /* Future: TYPE_INTRINSIC_ALIGN_OF, TYPE_INTRINSIC_TYPE_NAME, etc. */
} AstTypeIntrinsicKind;

struct AstExpr {
    AstExprKind kind;
    AstLocation location;

    union {
        long long integer_value;
        double float_value;
        char* string_value;
        char char_value;
        bool boolean_value;
        char* identifier;

        struct {
            AstOperator op;
            AstExpr* left;
            AstExpr* right;
        } binary;

        struct {
            AstOperator op;
            AstExpr* operand;
        } unary;

        struct {
            AstExpr* callee;
            AstExpr** arguments;
            size_t argument_count;
            AstType** generic_args;
            size_t generic_count;
        } call;


        struct {
            AstExpr* object;
            char* member_name;
            bool is_variant_access;
        } member;

        struct {
            AstExpr* object;
            AstExpr* index;
        } index;

        struct {
            AstExpr* start;
            AstExpr* end;
        } range;

        struct {
            AstExpr** elements;
            size_t element_count;
        } array;

        struct {
            char* type_name;
            AstStructInitField* fields;
            AstType** generic_args;
            size_t generic_count;
        } struct_init;


        struct {
            AstExpr* expression;
            AstType* target_type;
        } cast;

        struct {
            AstTypeIntrinsicKind kind;
            AstType* target_type;
        } type_intrinsic;

    };
};

/* =====================================================
   Statements
   ===================================================== */

typedef enum {
    AST_STMT_BLOCK,
    AST_STMT_LET,
    AST_STMT_CONST,
    AST_STMT_IF,
    AST_STMT_WHILE,
    AST_STMT_FOR,
    AST_STMT_BREAK,
    AST_STMT_CONTINUE,
    AST_STMT_RETURN,
    AST_STMT_EXPRESSION,
    AST_STMT_UNSAFE,
    AST_STMT_MATCH
} AstStmtKind;

typedef struct AstStmtList {
    AstStmt* statement;
    struct AstStmtList* next;
} AstStmtList;

typedef struct AstMatchArm {
    AstExpr* pattern;
    bool is_wildcard;
    AstStmt* body;
    struct AstMatchArm* next;
} AstMatchArm;

struct AstStmt {
    AstStmtKind kind;
    AstLocation location;

    union {
        struct {
            AstStmtList* statements;
        } block;

        struct {
            char* name;
            AstType* type;
            AstExpr* initializer;
        } variable;

        struct {
            AstExpr* condition;
            AstStmt* then_branch;
            AstStmt* else_branch;
        } if_stmt;

        struct {
            AstExpr* condition;
            AstStmt* body;
        } while_stmt;

        struct {
            char* variable;
            AstExpr* iterable;
            AstStmt* body;
        } for_stmt;

        struct {
            AstExpr* value;
        } return_stmt;

        struct {
            AstExpr* expression;
        } expression_stmt;

        struct {
            AstStmt* body;
        } unsafe_stmt;

        struct {
            AstExpr* value;
            AstMatchArm* arms;
        } match_stmt;
    };
};

/* =====================================================
   Function declarations
   ===================================================== */

typedef struct AstParameter {
    char* name;
    AstType* type;
    struct AstParameter* next;
} AstParameter;

typedef struct {
    char* name;
    AstTypeParam* generic_params;
    AstParameter* parameters;
    AstType* return_type;
    AstStmt* body;

    bool is_external;
    char* abi_name;

    AstLocation location;
} AstFunction;

/* =====================================================
   Struct declarations
   ===================================================== */

typedef struct AstField {
    char* name;
    AstType* type;
    struct AstField* next;
} AstField;

typedef struct {
    char* name;
    AstTypeParam* generic_params;
    AstField* fields;
    AstLocation location;
} AstStruct;

/* =====================================================
   Enum declarations
   ===================================================== */

typedef struct AstEnumVariant {
    char* name;
    AstType** payload_types;
    size_t payload_count;
    struct AstEnumVariant* next;
} AstEnumVariant;

typedef struct {
    char* name;
    AstEnumVariant* variants;
    AstLocation location;
} AstEnum;

/* =====================================================
   Bind declarations
   ===================================================== */

typedef struct {
    char* unit_name;
    char* symbol_name;
    char* alias;
    AstLocation location;
} AstBind;

/* =====================================================
   Declarations
   ===================================================== */

typedef enum {
    AST_DECL_FUNCTION,
    AST_DECL_STRUCT,
    AST_DECL_ENUM,
    AST_DECL_BIND
} AstDeclKind;

struct AstDecl {
    AstDeclKind kind;

    union {
        AstFunction function;
        AstStruct structure;
        AstEnum enumeration;
        AstBind bind;
    };

    AstDecl* next;
};

/* =====================================================
   Unit
   ===================================================== */

struct AstUnit {
    char* name;

    AstTarget target;
    AstMemoryMode memory_mode;
    AstTypeMode type_mode;

    bool unsafe_mode;

    AstDecl* declarations;
    AstLocation location;

    AstUnit* next;
};

/* =====================================================
   Program
   ===================================================== */

struct AstProgram {
    AstUnit* units;
};

/* =====================================================
   AST lifecycle
   ===================================================== */

AstProgram* ast_program_new(void);

void ast_program_free(AstProgram* program);

void ast_type_free(AstType* type);

void ast_type_params_free(AstTypeParam* params);

void ast_expr_free(AstExpr* expression);

void ast_stmt_free(AstStmt* statement);

void ast_decl_free(AstDecl* declaration);

void ast_unit_free(AstUnit* unit);

#endif
