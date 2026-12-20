#include "semantic_model.h"
#include "parser.h"
#include "semantic.h"

#include <stdio.h>

static int passed = 0;
static int failed = 0;

#define TEST(condition, name)                         \
    do {                                              \
        if (condition) {                              \
            passed++;                                 \
            printf("[PASS] %s\n", name);              \
        } else {                                      \
            failed++;                                 \
            printf("[FAIL] %s\n", name);              \
        }                                             \
    } while (0)

static void test_symbol_lookup(void) {
    SemanticScope global_scope = {0};
    SemanticScope function_scope = {0};
    SemanticScope block_scope = {0};

    SemanticSymbol global_symbol = {0};
    SemanticSymbol function_symbol = {0};
    SemanticSymbol local_symbol = {0};

    global_symbol.name = "value";
    function_symbol.name = "value";
    local_symbol.name = "value";

    global_scope.symbols = &global_symbol;

    function_scope.parent = &global_scope;
    function_scope.symbols = &function_symbol;

    block_scope.parent = &function_scope;
    block_scope.symbols = &local_symbol;

    TEST(
        semantic_model_lookup_symbol(
            &block_scope,
            "value"
        ) == &local_symbol,
        "Resolve symbol in current scope"
    );

    TEST(
        semantic_model_lookup_symbol(
            &function_scope,
            "value"
        ) == &function_symbol,
        "Resolve symbol in parent scope"
    );

    TEST(
        semantic_model_lookup_symbol(
            &global_scope,
            "value"
        ) == &global_symbol,
        "Resolve symbol in global scope"
    );

    TEST(
        semantic_model_lookup_symbol(
            &block_scope,
            "missing"
        ) == NULL,
        "Return NULL for unknown symbol"
    );

    TEST(
        semantic_model_lookup_symbol(
            NULL,
            "value"
        ) == NULL,
        "Reject NULL scope"
    );

    TEST(
        semantic_model_lookup_symbol(
            &block_scope,
            NULL
        ) == NULL,
        "Reject NULL symbol name"
    );
}

static void test_model_queries(void) {
    SemanticModel model = {0};

    SemanticType integer_type = {0};
    SemanticType boolean_type = {0};

    integer_type.name = "i32";
    integer_type.kind = SEMANTIC_TYPE_INTEGER;
    integer_type.bit_width = 32;
    integer_type.is_signed = true;
    integer_type.next = &boolean_type;

    boolean_type.name = "bool";
    boolean_type.kind = SEMANTIC_TYPE_BOOL;

    model.types = &integer_type;

    SemanticFunction function = {0};
    function.name = "compute";
    function.return_type = &integer_type;

    model.functions = &function;

    SemanticStruct structure = {0};
    structure.name = "Point";

    model.structures = &structure;

    SemanticEnum enumeration = {0};
    enumeration.name = "Color";

    model.enumerations = &enumeration;

    TEST(
        semantic_model_find_type(&model, "i32") == &integer_type,
        "Find integer type"
    );

    TEST(
        semantic_model_find_type(&model, "bool") == &boolean_type,
        "Find boolean type"
    );

    TEST(
        semantic_model_find_type(&model, "missing") == NULL,
        "Reject unknown type"
    );

    TEST(
        semantic_model_find_type(NULL, "i32") == NULL,
        "Reject NULL model in type lookup"
    );

    TEST(
        semantic_model_find_function(&model, "compute") == &function,
        "Find function"
    );

    TEST(
        semantic_model_find_function(&model, "missing") == NULL,
        "Reject unknown function"
    );

    TEST(
        semantic_model_find_function(NULL, "compute") == NULL,
        "Reject NULL model in function lookup"
    );

    TEST(
        semantic_model_find_struct(&model, "Point") == &structure,
        "Find struct"
    );

    TEST(
        semantic_model_find_struct(&model, "Missing") == NULL,
        "Reject unknown struct"
    );

    TEST(
        semantic_model_find_enum(&model, "Color") == &enumeration,
        "Find enum"
    );

    TEST(
        semantic_model_find_enum(&model, "Missing") == NULL,
        "Reject unknown enum"
    );

    AstExpr identifier = {0};
    identifier.kind = AST_EXPR_IDENTIFIER;
    identifier.identifier = "value";

    SemanticSymbol symbol = {0};
    symbol.name = "value";
    symbol.type = &integer_type;

    SemanticExpressionInfo identifier_info = {0};
    identifier_info.expression = &identifier;
    identifier_info.type = &integer_type;
    identifier_info.resolved_symbol = &symbol;

    model.expressions = &identifier_info;

    TEST(
        semantic_model_get_expression_info(
            &model,
            &identifier
        ) == &identifier_info,
        "Find expression information"
    );

    TEST(
        semantic_model_get_expression_type(
            &model,
            &identifier
        ) == &integer_type,
        "Get expression type"
    );

    TEST(
        semantic_model_resolve_identifier(
            &model,
            &identifier
        ) == &symbol,
        "Resolve identifier"
    );

    TEST(
        semantic_model_get_expression_info(
            &model,
            NULL
        ) == NULL,
        "Reject NULL expression information query"
    );

    TEST(
        semantic_model_get_expression_type(
            &model,
            NULL
        ) == NULL,
        "Reject NULL expression type query"
    );

    AstExpr integer_expression = {0};
    integer_expression.kind = AST_EXPR_INTEGER;

    TEST(
        semantic_model_resolve_identifier(
            &model,
            &integer_expression
        ) == NULL,
        "Reject non-identifier expression"
    );

    AstExpr callee = {0};
    callee.kind = AST_EXPR_IDENTIFIER;
    callee.identifier = "compute";

    AstExpr call = {0};
    call.kind = AST_EXPR_CALL;
    call.call.callee = &callee;

    SemanticExpressionInfo call_info = {0};
    call_info.expression = &call;
    call_info.resolved_function = &function;

    identifier_info.next = &call_info;

    TEST(
        semantic_model_resolve_call(
            &model,
            &call
        ) == &function,
        "Resolve call using expression information"
    );

    model.expressions = &identifier_info;
    identifier_info.next = NULL;

    TEST(
        semantic_model_resolve_call(
            &model,
            &call
        ) == &function,
        "Resolve direct call using function lookup fallback"
    );

    TEST(
        semantic_model_resolve_call(
            &model,
            &identifier
        ) == NULL,
        "Reject non-call expression"
    );

    TEST(
        semantic_model_resolve_call(
            NULL,
            &call
        ) == NULL,
        "Reject NULL model in call resolution"
    );
}

static void test_scope_queries(void) {
    SemanticModel model = {0};

    AstStmt function_statement = {0};
    AstStmt block_statement = {0};
    AstStmt sibling_statement = {0};
    AstStmt missing_statement = {0};

    SemanticScope global_scope = {0};
    SemanticScope function_scope = {0};
    SemanticScope block_scope = {0};
    SemanticScope sibling_scope = {0};

    function_scope.owner_statement = &function_statement;
    function_scope.parent = &global_scope;

    block_scope.owner_statement = &block_statement;
    block_scope.parent = &function_scope;

    sibling_scope.owner_statement = &sibling_statement;
    sibling_scope.parent = &global_scope;

    global_scope.first_child = &function_scope;
    function_scope.first_child = &block_scope;
    function_scope.next_sibling = &sibling_scope;

    model.global_scope = &global_scope;

    TEST(
        semantic_model_get_scope(
            &model,
            &function_statement
        ) == &function_scope,
        "Find function scope"
    );

    TEST(
        semantic_model_get_scope(
            &model,
            &block_statement
        ) == &block_scope,
        "Find nested block scope"
    );

    TEST(
        semantic_model_get_scope(
            &model,
            &sibling_statement
        ) == &sibling_scope,
        "Find sibling scope"
    );

    TEST(
        semantic_model_get_scope(
            &model,
            &missing_statement
        ) == NULL,
        "Return NULL for unknown statement scope"
    );

    TEST(
        semantic_model_get_scope(
            &model,
            NULL
        ) == NULL,
        "Reject NULL statement in scope lookup"
    );

    TEST(
        semantic_model_get_scope(
            NULL,
            &function_statement
        ) == NULL,
        "Reject NULL model in scope lookup"
    );
}

static void test_semantic_model_integration(void) {
    const char* source =
        "unit ModelIntegration {\n"
        "    struct Point {\n"
        "        x: i32,\n"
        "        y: i32\n"
        "    }\n"
        "\n"
        "    enum Color {\n"
        "        Red,\n"
        "        Green\n"
        "    }\n"
        "\n"
        "    define add(a: i32, b: i32) :: i32 {\n"
        "        let result = a + b;\n"
        "        return result;\n"
        "    }\n"
        "\n"
        "    define main() :: i32 {\n"
        "        let point: Point = Point {\n"
        "            x: 10,\n"
        "            y: 20\n"
        "        };\n"
        "        let color: Color = Color::Red;\n"
        "        return add(point.x, 5);\n"
        "    }\n"
        "}\n";

    Parser parser;
    parser_init(&parser, source);

    AstProgram* program = parser_parse(&parser);

    TEST(
        program != NULL && !parser_has_error(&parser),
        "Integration: source parses successfully"
    );

    if (!program || parser_has_error(&parser)) {
        ast_program_free(program);
        parser_destroy(&parser);
        return;
    }

    SemanticAnalyzer analyzer;
    semantic_init(&analyzer, program, NULL);

    bool semantic_ok = semantic_analyze(&analyzer);

    TEST(
        semantic_ok,
        "Integration: semantic analysis succeeds"
    );

    SemanticModel* model = analyzer.model;

    TEST(
        model != NULL,
        "Integration: SemanticModel exists"
    );

    if (semantic_ok && model) {
        TEST(
            model->program == program,
            "Integration: model references source AST"
        );

        TEST(
            semantic_model_find_type(model, "i32") != NULL,
            "Integration: built-in i32 type registered"
        );

        TEST(
            semantic_model_find_type(model, "Point") != NULL,
            "Integration: struct type registered"
        );

        TEST(
            semantic_model_find_type(model, "Color") != NULL,
            "Integration: enum type registered"
        );

        TEST(
            semantic_model_find_struct(model, "Point") != NULL,
            "Integration: struct metadata registered"
        );

        TEST(
            semantic_model_find_enum(model, "Color") != NULL,
            "Integration: enum metadata registered"
        );

        SemanticFunction* add_function =
            semantic_model_find_function(model, "add");

        TEST(
            add_function != NULL,
            "Integration: add function registered"
        );

        if (add_function) {
            TEST(
                add_function->parameter_count == 2,
                "Integration: function parameters registered"
            );

            TEST(
                add_function->root_scope != NULL,
                "Integration: function root scope registered"
            );

            TEST(
                semantic_model_lookup_symbol(
                    add_function->root_scope,
                    "a"
                ) != NULL,
                "Integration: parameter symbol registered"
            );
        }

        TEST(
            model->global_scope != NULL &&
            model->global_scope->first_child != NULL,
            "Integration: function scopes linked to global scope"
        );

        TEST(
            model->expressions != NULL,
            "Integration: expression metadata populated"
        );

        TEST(
            model->type_infos != NULL,
            "Integration: AST type mappings populated"
        );

        TEST(
            model->structures->fields != NULL,
            "Integration: struct fields populated"
        );

        TEST(
            model->enumerations->variants != NULL,
            "Integration: enum variants populated"
        );

        SemanticStruct* point =
            semantic_model_find_struct(model, "Point");

        SemanticEnum* color =
            semantic_model_find_enum(model, "Color");

        TEST(
            point && point->field_count == 2,
            "Integration: struct field count is correct"
        );

        TEST(
            point &&
            point->fields &&
            point->fields->index == 0,
            "Integration: first struct field index is correct"
        );

        TEST(
            point &&
            point->fields &&
            point->fields->next &&
            point->fields->next->index == 1,
            "Integration: second struct field index is correct"
        );

        TEST(
            point &&
            point->fields &&
            point->fields->type != NULL,
            "Integration: struct field type resolved"
        );

        TEST(
            color && color->variant_count == 2,
            "Integration: enum variant count is correct"
        );

        TEST(
            color &&
            color->variants &&
            color->variants->index == 0 &&
            color->variants->next &&
            color->variants->next->index == 1,
            "Integration: enum variant indexes are correct"
        );

        size_t resolved_calls = 0;
        size_t resolved_fields = 0;
        size_t resolved_variants = 0;
        size_t initialized_structs = 0;

        for (SemanticExpressionInfo* info = model->expressions;
             info;
             info = info->next) {

            if (info->resolved_function) {
                resolved_calls++;
            }

            if (info->resolved_field) {
                resolved_fields++;
            }

            if (info->resolved_variant) {
                resolved_variants++;
            }

            if (info->initializer_fields) {
                initialized_structs++;
            }
        }

        TEST(
            resolved_calls > 0,
            "Integration: function calls are resolved"
        );

        TEST(
            resolved_fields > 0,
            "Integration: member fields are resolved"
        );

        TEST(
            resolved_variants > 0,
            "Integration: enum variants are resolved"
        );

        TEST(
            initialized_structs > 0,
            "Integration: struct initializer fields are recorded"
        );

        TEST(
            semantic_model_find_type(model, "Point")->kind ==
                SEMANTIC_TYPE_STRUCT,
            "Integration: struct semantic type kind is correct"
        );

        TEST(
            semantic_model_find_type(model, "Color")->kind ==
                SEMANTIC_TYPE_ENUM,
            "Integration: enum semantic type kind is correct"
        );
    }

    semantic_destroy(&analyzer);
    ast_program_free(program);
    parser_destroy(&parser);
}

int main(void) {
    printf("===== SEMANTIC MODEL TESTS =====\n\n");

    test_symbol_lookup();
    test_model_queries();
    test_scope_queries();
    test_semantic_model_integration();

    printf("\n===============================\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);
    printf("===============================\n");

    return failed == 0 ? 0 : 1;
}
