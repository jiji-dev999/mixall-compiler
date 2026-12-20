
#ifndef MIXALL_SEMANTIC_MODEL_H
#define MIXALL_SEMANTIC_MODEL_H

#include "ast.h"

#include <stddef.h>
#include <stdbool.h>

/* =====================================================
   Forward declarations
   ===================================================== */

typedef struct SemanticModel SemanticModel;
typedef struct SemanticType SemanticType;
typedef struct SemanticSymbol SemanticSymbol;
typedef struct SemanticScope SemanticScope;
typedef struct SemanticFunction SemanticFunction;
typedef struct SemanticStruct SemanticStruct;
typedef struct SemanticEnum SemanticEnum;
typedef struct SemanticField SemanticField;
typedef struct SemanticEnumVariant SemanticEnumVariant;
typedef struct SemanticExpressionInfo SemanticExpressionInfo;


/* =====================================================
   Semantic type kinds
   ===================================================== */

typedef enum {
    SEMANTIC_TYPE_VOID,
    SEMANTIC_TYPE_BOOL,
    SEMANTIC_TYPE_CHAR,
    SEMANTIC_TYPE_INTEGER,
    SEMANTIC_TYPE_FLOAT,
    SEMANTIC_TYPE_INTEGER_LITERAL,
    SEMANTIC_TYPE_FLOAT_LITERAL,
    SEMANTIC_TYPE_STRING,

    SEMANTIC_TYPE_POINTER,
    SEMANTIC_TYPE_ARRAY,

    SEMANTIC_TYPE_STRUCT,
    SEMANTIC_TYPE_ENUM,

    SEMANTIC_TYPE_UNKNOWN
} SemanticTypeKind;


/* =====================================================
   Semantic symbol kinds
   ===================================================== */

typedef enum {
    SEMANTIC_SYMBOL_VARIABLE,
    SEMANTIC_SYMBOL_CONSTANT,
    SEMANTIC_SYMBOL_PARAMETER,
    SEMANTIC_SYMBOL_LOOP_VARIABLE
} SemanticSymbolKind;


/* =====================================================
   Semantic types
   ===================================================== */

struct SemanticType {
    SemanticTypeKind kind;

    const char* name;

    const AstType* source_type;
    SemanticType** generic_args;
    size_t generic_count;

    SemanticType* element_type;
    size_t array_size;

    unsigned int bit_width;
    bool is_signed;

    const AstStruct* structure_declaration;
    const AstEnum* enum_declaration;

    SemanticType* next;
};


/* =====================================================
   Semantic symbols
   ===================================================== */

struct SemanticSymbol {
    SemanticSymbolKind kind;

    const char* name;
    SemanticType* type;

    bool is_mutable;

    const AstStmt* declaration;
    const AstParameter* parameter_declaration;

    SemanticScope* scope;

    SemanticSymbol* next;
};


/* =====================================================
   Semantic scopes
   ===================================================== */

struct SemanticScope {
    const AstStmt* owner_statement;
    const AstMatchArm* owner_match_arm;

    SemanticFunction* function;

    SemanticScope* parent;
    SemanticScope* first_child;
    SemanticScope* next_sibling;

    SemanticSymbol* symbols;
};


/* =====================================================
   Function parameters
   ===================================================== */

typedef struct SemanticParameter {
    const AstParameter* declaration;

    SemanticSymbol* symbol;
    SemanticType* type;

    struct SemanticParameter* next;
} SemanticParameter;


/* =====================================================
   Semantic functions
   ===================================================== */

struct SemanticFunction {
    const AstFunction* declaration;
    const AstUnit* unit;

    const char* name;

    SemanticType* return_type;

    SemanticParameter* parameters;
    size_t parameter_count;

    SemanticScope* root_scope;

    SemanticFunction* next;
};


/* =====================================================
   Struct fields
   ===================================================== */

struct SemanticField {
    const AstField* declaration;

    const char* name;
    SemanticType* type;

    size_t index;

    SemanticField* next;
};


/* =====================================================
   Struct initializer fields
   ===================================================== */

typedef struct SemanticInitializerField {
    const AstStructInitField* declaration;

    SemanticField* resolved_field;

    const AstExpr* value_expression;
    SemanticType* value_type;

    struct SemanticInitializerField* next;
} SemanticInitializerField;


/* =====================================================
   Array literal elements
   ===================================================== */

typedef struct SemanticArrayElement {
    size_t index;

    const AstExpr* expression;
    SemanticType* type;

    struct SemanticArrayElement* next;
} SemanticArrayElement;


/* =====================================================
   Semantic structs
   ===================================================== */

struct SemanticStruct {
    const AstStruct* declaration;

    const char* name;

    const AstType* source_type;

    SemanticType** generic_args;
    size_t generic_count;

    SemanticField* fields;
    size_t field_count;

    SemanticType* type;

    SemanticStruct* next;
};


/* =====================================================
   Enum variants
   ===================================================== */

struct SemanticEnumVariant {
    const AstEnumVariant* declaration;

    const char* name;

    SemanticType** payload_types;
    size_t payload_count;

    size_t index;

    SemanticEnumVariant* next;
};


/* =====================================================
   Semantic enums
   ===================================================== */

struct SemanticEnum {
    const AstEnum* declaration;

    const char* name;

    SemanticEnumVariant* variants;
    size_t variant_count;

    SemanticType* type;

    SemanticEnum* next;
};


/* =====================================================
   Expression resolution
   ===================================================== */

struct SemanticExpressionInfo {
    const AstExpr* expression;

    SemanticType* type;

    SemanticSymbol* resolved_symbol;
    SemanticFunction* resolved_function;
    SemanticField* resolved_field;
    SemanticEnumVariant* resolved_variant;

    AstOperator operator;

    const AstExpr* left_operand;
    const AstExpr* right_operand;
    const AstExpr* unary_operand;

    SemanticInitializerField* initializer_fields;
    SemanticArrayElement* array_elements;

    bool is_lvalue;
    bool is_mutable;
    bool is_type_reference;

    SemanticExpressionInfo* next;
};


/* =====================================================
   Semantic model
   ===================================================== */

typedef struct SemanticTypeInfo {
    const AstType* source_type;
    SemanticType* resolved_type;

    struct SemanticTypeInfo* next;
} SemanticTypeInfo;

struct SemanticModel {
    const AstProgram* program;

    SemanticType* types;
    SemanticTypeInfo* type_infos;

    SemanticFunction* functions;
    SemanticStruct* structures;
    SemanticEnum* enumerations;

    SemanticScope* global_scope;

    SemanticExpressionInfo* expressions;

    size_t error_count;
};


/* =====================================================
   Model lifecycle
   ===================================================== */

SemanticModel* semantic_model_new(
    const AstProgram* program
);

void semantic_model_free(
    SemanticModel* model
);


/* =====================================================
   Type queries
   ===================================================== */

SemanticType* semantic_model_find_type(
    const SemanticModel* model,
    const char* name
);


/* =====================================================
   Expression queries
   ===================================================== */

const SemanticExpressionInfo* semantic_model_get_expression_info(
    const SemanticModel* model,
    const AstExpr* expression
);

SemanticType* semantic_model_get_expression_type(
    const SemanticModel* model,
    const AstExpr* expression
);


/* =====================================================
   Symbol resolution
   ===================================================== */

SemanticSymbol* semantic_model_resolve_identifier(
    const SemanticModel* model,
    const AstExpr* identifier
);

SemanticSymbol* semantic_model_lookup_symbol(
    const SemanticScope* scope,
    const char* name
);


/* =====================================================
   Function queries
   ===================================================== */

SemanticFunction* semantic_model_find_function(
    const SemanticModel* model,
    const char* name
);

SemanticFunction* semantic_model_resolve_call(
    const SemanticModel* model,
    const AstExpr* call
);


/* =====================================================
   Aggregate queries
   ===================================================== */

SemanticStruct* semantic_model_find_struct(
    const SemanticModel* model,
    const char* name
);

SemanticEnum* semantic_model_find_enum(
    const SemanticModel* model,
    const char* name
);


/* =====================================================
   Scope queries
   ===================================================== */

SemanticScope* semantic_model_get_scope(
    const SemanticModel* model,
    const AstStmt* statement
);

SemanticScope* semantic_model_get_match_arm_scope(
    const SemanticModel* model,
    const AstMatchArm* arm
);

#endif
