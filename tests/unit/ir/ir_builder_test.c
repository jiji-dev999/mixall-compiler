#include "ir_builder.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

/* =====================================================
   Builder lifecycle tests
   ===================================================== */

static void test_builder_lifecycle(void) {
    AstProgram* program = ast_program_new();
    SemanticModel* model = semantic_model_new(program);
    IRModule* module = ir_module_new("builder_test");

    assert(program);
    assert(model);
    assert(module);

    IRBuilder* builder = ir_builder_new(
        module,
        model,
        program
    );

    assert(builder);
    assert(builder->module == module);
    assert(builder->semantic_model == model);
    assert(builder->program == program);

    ir_builder_free(builder);

    ir_module_free(module);
    semantic_model_free(model);
    ast_program_free(program);
}

/* =====================================================
   Primitive type conversion tests
   ===================================================== */

static void test_primitive_type_conversion(void) {
    AstProgram* program = ast_program_new();
    SemanticModel* model = semantic_model_new(program);
    IRModule* module = ir_module_new("type_test");

    assert(program && model && module);

    IRBuilder* builder = ir_builder_new(
        module,
        model,
        program
    );

    assert(builder);

    SemanticType boolean_type = {
        .kind = SEMANTIC_TYPE_BOOL
    };

    SemanticType char_type = {
        .kind = SEMANTIC_TYPE_CHAR
    };

    SemanticType signed_integer = {
        .kind = SEMANTIC_TYPE_INTEGER,
        .bit_width = 32,
        .is_signed = true
    };

    SemanticType unsigned_integer = {
        .kind = SEMANTIC_TYPE_INTEGER,
        .bit_width = 64,
        .is_signed = false
    };

    SemanticType float_type = {
        .kind = SEMANTIC_TYPE_FLOAT,
        .bit_width = 64
    };

    IRType* boolean_ir = ir_builder_get_type(
        builder,
        &boolean_type
    );

    IRType* char_ir = ir_builder_get_type(
        builder,
        &char_type
    );

    IRType* signed_ir = ir_builder_get_type(
        builder,
        &signed_integer
    );

    IRType* unsigned_ir = ir_builder_get_type(
        builder,
        &unsigned_integer
    );

    IRType* float_ir = ir_builder_get_type(
        builder,
        &float_type
    );

    assert(boolean_ir && boolean_ir->kind == IR_TYPE_BOOL);
    assert(char_ir && char_ir->kind == IR_TYPE_CHAR);
    assert(signed_ir && signed_ir->kind == IR_TYPE_I32);
    assert(unsigned_ir && unsigned_ir->kind == IR_TYPE_U64);
    assert(float_ir && float_ir->kind == IR_TYPE_F64);

    ir_builder_free(builder);

    ir_module_free(module);
    semantic_model_free(model);
    ast_program_free(program);
}

/* =====================================================
   Pointer and array conversion tests
   ===================================================== */

static void test_aggregate_type_conversion(void) {
    AstProgram* program = ast_program_new();
    SemanticModel* model = semantic_model_new(program);
    IRModule* module = ir_module_new("aggregate_test");

    assert(program && model && module);

    IRBuilder* builder = ir_builder_new(
        module,
        model,
        program
    );

    assert(builder);

    SemanticType integer_type = {
        .kind = SEMANTIC_TYPE_INTEGER,
        .bit_width = 32,
        .is_signed = true
    };

    SemanticType pointer_type = {
        .kind = SEMANTIC_TYPE_POINTER,
        .element_type = &integer_type
    };

    SemanticType array_type = {
        .kind = SEMANTIC_TYPE_ARRAY,
        .element_type = &integer_type,
        .array_size = 5
    };

    IRType* pointer_ir = ir_builder_get_type(
        builder,
        &pointer_type
    );

    IRType* array_ir = ir_builder_get_type(
        builder,
        &array_type
    );

    assert(pointer_ir);
    assert(pointer_ir->kind == IR_TYPE_POINTER);
    assert(pointer_ir->element_type);
    assert(pointer_ir->element_type->kind == IR_TYPE_I32);

    assert(array_ir);
    assert(array_ir->kind == IR_TYPE_ARRAY);
    assert(array_ir->array_size == 5);
    assert(array_ir->element_type);
    assert(array_ir->element_type->kind == IR_TYPE_I32);

    ir_builder_free(builder);

    ir_module_free(module);
    semantic_model_free(model);
    ast_program_free(program);
}

/* =====================================================
   Struct and enum conversion tests
   ===================================================== */

static void test_struct_and_enum_conversion(void) {
    AstProgram* program = ast_program_new();
    SemanticModel* model = semantic_model_new(program);
    IRModule* module = ir_module_new("named_aggregates");

    assert(program && model && module);

    IRBuilder* builder = ir_builder_new(
        module,
        model,
        program
    );

    assert(builder);

    SemanticType integer_type = {
        .kind = SEMANTIC_TYPE_INTEGER,
        .bit_width = 32,
        .is_signed = true
    };

    SemanticType boolean_type = {
        .kind = SEMANTIC_TYPE_BOOL
    };

    SemanticField* second_field = calloc(
        1,
        sizeof(SemanticField)
    );

    SemanticField* first_field = calloc(
        1,
        sizeof(SemanticField)
    );

    assert(first_field && second_field);

    second_field->name = "enabled";
    second_field->type = &boolean_type;
    second_field->index = 1;

    first_field->name = "value";
    first_field->type = &integer_type;
    first_field->index = 0;
    first_field->next = second_field;

    SemanticStruct* structure = calloc(
        1,
        sizeof(SemanticStruct)
    );

    assert(structure);

    structure->name = "Record";
    structure->fields = first_field;
    structure->field_count = 2;

    SemanticType** payload_types = calloc(
        2,
        sizeof(SemanticType*)
    );

    SemanticEnumVariant* second_variant = calloc(
        1,
        sizeof(SemanticEnumVariant)
    );

    SemanticEnumVariant* first_variant = calloc(
        1,
        sizeof(SemanticEnumVariant)
    );

    assert(payload_types);
    assert(first_variant && second_variant);

    payload_types[0] = &integer_type;
    payload_types[1] = &boolean_type;

    second_variant->name = "Disabled";
    second_variant->payload_types = NULL;
    second_variant->payload_count = 0;
    second_variant->index = 1;

    first_variant->name = "Enabled";
    first_variant->payload_types = payload_types;
    first_variant->payload_count = 2;
    first_variant->index = 0;
    first_variant->next = second_variant;

    SemanticEnum* enumeration = calloc(
        1,
        sizeof(SemanticEnum)
    );

    assert(enumeration);

    enumeration->name = "Status";
    enumeration->variants = first_variant;
    enumeration->variant_count = 2;

    model->structures = structure;
    model->enumerations = enumeration;

    assert(ir_builder_build_aggregate_types(builder));

    IRType* record_ir = ir_builder_get_type(
        builder,
        &(SemanticType) {
            .kind = SEMANTIC_TYPE_STRUCT,
            .name = "Record"
        }
    );

    IRType* status_value_ir = ir_builder_get_type(
        builder,
        &(SemanticType) {
            .kind = SEMANTIC_TYPE_ENUM,
            .name = "Status"
        }
    );

    IRType* status_ir = NULL;

    for (IRType* type = module->types; type; type = type->next) {
        if (type->kind == IR_TYPE_ENUM &&
            type->name &&
            strcmp(type->name, "Status") == 0) {
            status_ir = type;
            break;
        }
    }

    assert(record_ir);
    assert(status_value_ir);
    assert(status_value_ir->kind == IR_TYPE_I32);
    assert(record_ir->kind == IR_TYPE_STRUCT);

    assert(record_ir->fields);
    assert(strcmp(record_ir->fields->name, "value") == 0);
    assert(record_ir->fields->type->kind == IR_TYPE_I32);

    assert(record_ir->fields->next);
    assert(strcmp(record_ir->fields->next->name, "enabled") == 0);
    assert(record_ir->fields->next->type->kind == IR_TYPE_BOOL);

    assert(status_ir);
    assert(status_ir->kind == IR_TYPE_ENUM);

    assert(status_ir->variants);
    assert(strcmp(status_ir->variants->name, "Enabled") == 0);
    assert(status_ir->variants->payload_count == 2);

    assert(status_ir->variants->payload_types[0]->kind == IR_TYPE_I32);
    assert(status_ir->variants->payload_types[1]->kind == IR_TYPE_BOOL);

    assert(status_ir->variants->next);
    assert(strcmp(status_ir->variants->next->name, "Disabled") == 0);
    assert(status_ir->variants->next->payload_count == 0);

    assert(!ir_builder_build_aggregate_types(builder));

    ir_builder_free(builder);

    ir_module_free(module);
    semantic_model_free(model);
    ast_program_free(program);
}


/* =====================================================
   Function signature and entry block tests
   ===================================================== */

typedef struct {
    AstProgram* program;
    SemanticModel* model;
    IRModule* module;
    IRBuilder* builder;
} IRBuilderTestFixture;

static char* test_copy_string(const char* source) {
    size_t length = strlen(source);
    char* copy = malloc(length + 1);

    assert(copy);
    memcpy(copy, source, length + 1);

    return copy;
}

static SemanticType* test_add_type(
    SemanticModel* model,
    SemanticTypeKind kind,
    unsigned int bit_width,
    bool is_signed
) {
    SemanticType* type = calloc(1, sizeof(SemanticType));

    assert(type);

    type->kind = kind;
    type->bit_width = bit_width;
    type->is_signed = is_signed;

    type->next = model->types;
    model->types = type;

    return type;
}

static void test_fixture_init(
    IRBuilderTestFixture* fixture
) {
    memset(fixture, 0, sizeof(*fixture));

    fixture->program = ast_program_new();
    assert(fixture->program);

    fixture->model = semantic_model_new(fixture->program);
    assert(fixture->model);

    fixture->module = ir_module_new("function_builder_test");
    assert(fixture->module);

    fixture->program->units = calloc(1, sizeof(AstUnit));
    assert(fixture->program->units);

    fixture->program->units->name = test_copy_string("test");

    fixture->builder = ir_builder_new(
        fixture->module,
        fixture->model,
        fixture->program
    );

    assert(fixture->builder);
}

static void test_fixture_destroy(
    IRBuilderTestFixture* fixture
) {
    ir_builder_free(fixture->builder);
    ir_module_free(fixture->module);
    semantic_model_free(fixture->model);
    ast_program_free(fixture->program);
}

static SemanticFunction* test_add_function(
    IRBuilderTestFixture* fixture,
    const char* name,
    SemanticType* return_type,
    bool has_body,
    SemanticType** parameter_types,
    const char** parameter_names,
    size_t parameter_count
) {
    AstDecl* declaration = calloc(1, sizeof(AstDecl));
    SemanticFunction* function = calloc(
        1,
        sizeof(SemanticFunction)
    );

    assert(declaration && function);

    declaration->kind = AST_DECL_FUNCTION;
    declaration->function.name = test_copy_string(name);

    declaration->function.is_external = !has_body;

    if (!has_body) {
        declaration->function.abi_name = test_copy_string("C");
        assert(declaration->function.abi_name);
    }

    if (has_body) {
        declaration->function.body = calloc(1, sizeof(AstStmt));
        assert(declaration->function.body);

        declaration->function.body->kind = AST_STMT_BLOCK;
    }

    AstUnit* unit = fixture->program->units;

    if (!unit->declarations) {
        unit->declarations = declaration;
    } else {
        AstDecl* last = unit->declarations;

        while (last->next) {
            last = last->next;
        }

        last->next = declaration;
    }

    function->declaration = &declaration->function;
    function->unit = unit;
    function->name = declaration->function.name;
    function->return_type = return_type;
    function->parameter_count = parameter_count;

    SemanticParameter** semantic_tail = &function->parameters;
    AstParameter** ast_tail = &declaration->function.parameters;

    for (size_t i = 0; i < parameter_count; i++) {
        AstParameter* ast_parameter = calloc(
            1,
            sizeof(AstParameter)
        );

        SemanticParameter* semantic_parameter = calloc(
            1,
            sizeof(SemanticParameter)
        );

        assert(ast_parameter && semantic_parameter);

        ast_parameter->name = test_copy_string(parameter_names[i]);

        *ast_tail = ast_parameter;
        ast_tail = &ast_parameter->next;

        semantic_parameter->declaration = ast_parameter;
        semantic_parameter->type = parameter_types[i];

        *semantic_tail = semantic_parameter;
        semantic_tail = &semantic_parameter->next;
    }

    SemanticFunction** function_tail = &fixture->model->functions;

    while (*function_tail) {
        function_tail = &(*function_tail)->next;
    }

    *function_tail = function;

    return function;
}

static IRFunction* test_find_ir_function(
    IRModule* module,
    const char* name
) {
    for (IRFunction* function = module->functions;
         function;
         function = function->next) {

        if (function->name &&
            strcmp(function->name, name) == 0) {
            return function;
        }
    }

    return NULL;
}

static void test_register_expression_info(
    IRBuilderTestFixture* fixture,
    const AstExpr* expression,
    SemanticType* type,
    SemanticSymbol* symbol
) {
    SemanticExpressionInfo* info = calloc(
        1,
        sizeof(SemanticExpressionInfo)
    );

    assert(info);

    info->expression = expression;
    info->type = type;
    info->resolved_symbol = symbol;

    info->next = fixture->model->expressions;
    fixture->model->expressions = info;
}

static SemanticScope* test_create_scope(
    IRBuilderTestFixture* fixture,
    SemanticFunction* function,
    const AstStmt* owner,
    SemanticScope* parent
) {
    SemanticScope* scope = calloc(1, sizeof(SemanticScope));
    assert(scope);

    scope->owner_statement = owner;
    scope->function = function;
    scope->parent = parent;

    SemanticScope** tail = parent
        ? &parent->first_child
        : &fixture->model->global_scope->first_child;

    while (*tail) {
        tail = &(*tail)->next_sibling;
    }

    *tail = scope;

    if (!parent) {
        function->root_scope = scope;
    }

    return scope;
}

static SemanticSymbol* test_add_local_symbol(
    SemanticScope* scope,
    const AstStmt* declaration,
    SemanticType* type,
    SemanticSymbolKind kind,
    bool is_mutable
) {
    SemanticSymbol* symbol = calloc(1, sizeof(SemanticSymbol));
    assert(symbol);

    symbol->kind = kind;
    symbol->name = declaration->variable.name;
    symbol->type = type;
    symbol->is_mutable = is_mutable;
    symbol->declaration = declaration;
    symbol->scope = scope;

    symbol->next = scope->symbols;
    scope->symbols = symbol;

    return symbol;
}

static void test_append_statement(
    AstStmt* block,
    AstStmt* statement
) {
    AstStmtList* item = calloc(1, sizeof(AstStmtList));
    assert(item);

    item->statement = statement;

    AstStmtList** tail = &block->block.statements;

    while (*tail) {
        tail = &(*tail)->next;
    }

    *tail = item;
}

static void test_integer_binary_operation(
    const char* name,
    AstOperator ast_operator,
    IROpcode expected_opcode,
    long long left_value,
    long long right_value
) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "main",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    AstExpr* left = calloc(1, sizeof(AstExpr));
    AstExpr* right = calloc(1, sizeof(AstExpr));
    AstExpr* binary = calloc(1, sizeof(AstExpr));

    assert(left && right && binary);

    left->kind = AST_EXPR_INTEGER;
    left->integer_value = left_value;

    right->kind = AST_EXPR_INTEGER;
    right->integer_value = right_value;

    binary->kind = AST_EXPR_BINARY;
    binary->binary.op = ast_operator;
    binary->binary.left = left;
    binary->binary.right = right;

    SemanticExpressionInfo* left_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* right_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* binary_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(left_info && right_info && binary_info);

    left_info->expression = left;
    left_info->type = i32;
    left_info->next = right_info;

    right_info->expression = right;
    right_info->type = i32;
    right_info->next = binary_info;

    binary_info->expression = binary;
    binary_info->type = i32;

    fixture.model->expressions = left_info;

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = binary;

    statement_list->statement = return_statement;

    function->declaration->body->block.statements = statement_list;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "main"
    );

    assert(ir_function);
    assert(ir_function->first_block);

    IRBasicBlock* entry = ir_function->first_block;

    IRInstruction* first = entry->first_instruction;
    IRInstruction* second = first ? first->next : NULL;
    IRInstruction* operation = second ? second->next : NULL;

    assert(first);
    assert(second);
    assert(operation);
    assert(operation->next == NULL);

    assert(first->opcode == IR_OP_CONSTANT);
    assert(second->opcode == IR_OP_CONSTANT);

    assert(first->constant_value.signed_integer == left_value);
    assert(second->constant_value.signed_integer == right_value);

    assert(operation->opcode == expected_opcode);
    assert(operation->operand_count == 2);
    assert(operation->operands[0] == first->result);
    assert(operation->operands[1] == second->result);

    assert(operation->result);
    assert(operation->result->type->kind == IR_TYPE_I32);

    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value == operation->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] %s\n", name);

    test_fixture_destroy(&fixture);
}

static void test_integer_arithmetic_operations(void) {
    test_integer_binary_operation(
        "Integer subtraction",
        AST_OP_SUB,
        IR_OP_SUB,
        50,
        8
    );

    test_integer_binary_operation(
        "Integer multiplication",
        AST_OP_MUL,
        IR_OP_MUL,
        6,
        7
    );

    test_integer_binary_operation(
        "Integer division",
        AST_OP_DIV,
        IR_OP_DIV,
        42,
        2
    );

    test_integer_binary_operation(
        "Integer modulo",
        AST_OP_MOD,
        IR_OP_MOD,
        22,
        5
    );
}

static void test_integer_negation(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "main",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    AstExpr* literal = calloc(1, sizeof(AstExpr));
    AstExpr* unary = calloc(1, sizeof(AstExpr));

    assert(literal && unary);

    literal->kind = AST_EXPR_INTEGER;
    literal->integer_value = 42;

    unary->kind = AST_EXPR_UNARY;
    unary->unary.op = AST_OP_NEGATE;
    unary->unary.operand = literal;

    SemanticExpressionInfo* literal_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* unary_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(literal_info && unary_info);

    literal_info->expression = literal;
    literal_info->type = i32;
    literal_info->next = unary_info;

    unary_info->expression = unary;
    unary_info->type = i32;

    fixture.model->expressions = literal_info;

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = unary;

    statement_list->statement = return_statement;

    function->declaration->body->block.statements = statement_list;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "main"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;

    IRInstruction* constant = entry->first_instruction;
    IRInstruction* negate = constant ? constant->next : NULL;

    assert(constant);
    assert(negate);

    assert(constant->opcode == IR_OP_CONSTANT);
    assert(constant->constant_value.signed_integer == 42);

    assert(negate->opcode == IR_OP_NEGATE);
    assert(negate->operand_count == 1);
    assert(negate->operands[0] == constant->result);

    assert(entry->terminator);
    assert(entry->terminator->return_value == negate->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Integer unary negation\n");

    test_fixture_destroy(&fixture);
}

static void test_nested_integer_expression(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "main",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    AstExpr* left = calloc(1, sizeof(AstExpr));
    AstExpr* right = calloc(1, sizeof(AstExpr));
    AstExpr* addition = calloc(1, sizeof(AstExpr));
    AstExpr* negation = calloc(1, sizeof(AstExpr));

    assert(left && right && addition && negation);

    left->kind = AST_EXPR_INTEGER;
    left->integer_value = 20;

    right->kind = AST_EXPR_INTEGER;
    right->integer_value = 22;

    addition->kind = AST_EXPR_BINARY;
    addition->binary.op = AST_OP_ADD;
    addition->binary.left = left;
    addition->binary.right = right;

    negation->kind = AST_EXPR_UNARY;
    negation->unary.op = AST_OP_NEGATE;
    negation->unary.operand = addition;

    SemanticExpressionInfo* left_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* right_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* addition_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* negation_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(left_info && right_info);
    assert(addition_info && negation_info);

    left_info->expression = left;
    left_info->type = i32;
    left_info->next = right_info;

    right_info->expression = right;
    right_info->type = i32;
    right_info->next = addition_info;

    addition_info->expression = addition;
    addition_info->type = i32;
    addition_info->next = negation_info;

    negation_info->expression = negation;
    negation_info->type = i32;

    fixture.model->expressions = left_info;

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = negation;

    statement_list->statement = return_statement;

    function->declaration->body->block.statements = statement_list;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "main"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;

    IRInstruction* first = entry->first_instruction;
    IRInstruction* second = first ? first->next : NULL;
    IRInstruction* add = second ? second->next : NULL;
    IRInstruction* negate = add ? add->next : NULL;

    assert(first && second && add && negate);

    assert(first->opcode == IR_OP_CONSTANT);
    assert(second->opcode == IR_OP_CONSTANT);

    assert(add->opcode == IR_OP_ADD);
    assert(add->operands[0] == first->result);
    assert(add->operands[1] == second->result);

    assert(negate->opcode == IR_OP_NEGATE);
    assert(negate->operands[0] == add->result);
    assert(negate->next == NULL);

    assert(entry->terminator);
    assert(entry->terminator->return_value == negate->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Nested integer expression\n");

    test_fixture_destroy(&fixture);
}

static void test_function_signatures(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* boolean = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_BOOL,
        0,
        false
    );

    SemanticType* void_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_VOID,
        0,
        false
    );

    SemanticType* parameter_types[] = {
        i32,
        boolean
    };

    const char* parameter_names[] = {
        "value",
        "enabled"
    };

    test_add_function(
        &fixture,
        "calculate",
        i32,
        true,
        parameter_types,
        parameter_names,
        2
    );

    test_add_function(
        &fixture,
        "external_notify",
        void_type,
        false,
        NULL,
        NULL,
        0
    );

    assert(!fixture.builder->function_signatures_built);

    assert(ir_builder_build_function_signatures(fixture.builder));

    assert(fixture.builder->function_signatures_built);

    IRFunction* calculate = test_find_ir_function(
        fixture.module,
        "calculate"
    );

    IRFunction* external = test_find_ir_function(
        fixture.module,
        "external_notify"
    );

    assert(calculate);
    assert(calculate->return_type->kind == IR_TYPE_I32);
    assert(!calculate->is_external);
    assert(calculate->parameter_count == 2);

    assert(calculate->parameters);
    assert(strcmp(calculate->parameters->name, "value") == 0);
    assert(calculate->parameters->value->type->kind == IR_TYPE_I32);

    assert(calculate->parameters->next);
    assert(strcmp(calculate->parameters->next->name, "enabled") == 0);
    assert(
        calculate->parameters->next->value->type->kind ==
        IR_TYPE_BOOL
    );

    assert(external);
    assert(external->return_type->kind == IR_TYPE_VOID);
    assert(external->is_external);
    assert(external->parameter_count == 0);

    assert(!ir_builder_build_function_signatures(fixture.builder));

    test_fixture_destroy(&fixture);
}

static void test_function_entry_blocks(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* void_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_VOID,
        0,
        false
    );

    test_add_function(
        &fixture,
        "first",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    test_add_function(
        &fixture,
        "second",
        void_type,
        true,
        NULL,
        NULL,
        0
    );

    test_add_function(
        &fixture,
        "external_task",
        void_type,
        false,
        NULL,
        NULL,
        0
    );

    assert(!ir_builder_build_function_entries(fixture.builder));

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));

    assert(fixture.builder->function_entries_built);

    IRFunction* first = test_find_ir_function(
        fixture.module,
        "first"
    );

    IRFunction* second = test_find_ir_function(
        fixture.module,
        "second"
    );

    IRFunction* external = test_find_ir_function(
        fixture.module,
        "external_task"
    );

    assert(first && second && external);

    assert(first->first_block);
    assert(strcmp(first->first_block->name, "entry") == 0);
    assert(first->first_block == first->last_block);
    assert(first->first_block->next == NULL);

    assert(second->first_block);
    assert(strcmp(second->first_block->name, "entry") == 0);
    assert(second->first_block == second->last_block);
    assert(second->first_block->next == NULL);

    assert(external->is_external);
    assert(external->first_block == NULL);
    assert(external->last_block == NULL);

    assert(!ir_builder_build_function_entries(fixture.builder));

    test_fixture_destroy(&fixture);
}

/* =====================================================
   Function body construction tests
   ===================================================== */

static void test_function_body_construction(void) {
    AstProgram* program = ast_program_new();
    SemanticModel* model = semantic_model_new(program);
    IRModule* module = ir_module_new("function_body_test");

    assert(program && model && module);

    /*
     * Create AST unit.
     */
    AstUnit* unit = calloc(1, sizeof(AstUnit));
    assert(unit);

    unit->name = test_copy_string("main");
    assert(unit->name);

    program->units = unit;

    /*
     * Create an empty void function declaration.
     */
    AstDecl* declaration = calloc(1, sizeof(AstDecl));
    assert(declaration);

    declaration->kind = AST_DECL_FUNCTION;
    declaration->function.name = test_copy_string("empty_void");
    declaration->function.body = calloc(1, sizeof(AstStmt));

    assert(declaration->function.name);
    assert(declaration->function.body);

    declaration->function.body->kind = AST_STMT_BLOCK;

    unit->declarations = declaration;

    /*
     * Create the semantic void type.
     */
    SemanticType* void_type = calloc(1, sizeof(SemanticType));
    assert(void_type);

    void_type->kind = SEMANTIC_TYPE_VOID;
    model->types = void_type;

    /*
     * Register the semantic function.
     */
    SemanticFunction* semantic_function =
        calloc(1, sizeof(SemanticFunction));

    assert(semantic_function);

    semantic_function->declaration = &declaration->function;
    semantic_function->unit = unit;
    semantic_function->name = declaration->function.name;
    semantic_function->return_type = void_type;

    model->functions = semantic_function;

    /*
     * Create builder.
     */
    IRBuilder* builder = ir_builder_new(
        module,
        model,
        program
    );

    assert(builder);

    /*
     * Build signatures and entry blocks.
     */
    assert(ir_builder_build_function_signatures(builder));
    assert(ir_builder_build_function_entries(builder));

    /*
     * Build function bodies.
     */
    assert(ir_builder_build_function_bodies(builder));
    assert(builder->function_bodies_built);

    /*
     * Verify generated IR.
     */
    IRFunction* ir_function = module->functions;

    assert(ir_function);
    assert(strcmp(ir_function->name, "empty_void") == 0);
    assert(ir_function->return_type->kind == IR_TYPE_VOID);

    IRBasicBlock* entry = ir_function->first_block;

    assert(entry);
    assert(strcmp(entry->name, "entry") == 0);
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value == NULL);

    assert(ir_verify_module(module, stderr));

    /*
     * Repeated construction must be rejected.
     */
    assert(!ir_builder_build_function_bodies(builder));

    ir_builder_free(builder);
    ir_module_free(module);
    semantic_model_free(model);
    ast_program_free(program);
}

static void test_integer_return_construction(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* semantic_function = test_add_function(
        &fixture,
        "main",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(semantic_function);

    /*
     * Create integer expression: 42
     */
    AstExpr* expression = calloc(1, sizeof(AstExpr));
    assert(expression);

    expression->kind = AST_EXPR_INTEGER;
    expression->integer_value = 42;

    /*
     * Register semantic information for the expression.
     */
    SemanticExpressionInfo* expression_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(expression_info);

    expression_info->expression = expression;
    expression_info->type = i32;

    fixture.model->expressions = expression_info;

    /*
     * Create return statement.
     */
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = expression;

    statement_list->statement = return_statement;

    semantic_function->declaration->body->block.statements =
        statement_list;

    test_create_scope(
        &fixture,
        semantic_function,
        semantic_function->declaration->body,
        NULL
    );

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    /*
     * Inspect generated function.
     */
    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "main"
    );

    assert(ir_function);
    assert(ir_function->return_type->kind == IR_TYPE_I32);

    IRBasicBlock* entry = ir_function->first_block;

    assert(entry);
    assert(entry->first_instruction);
    assert(entry->first_instruction == entry->last_instruction);

    IRInstruction* constant = entry->first_instruction;

    assert(constant->opcode == IR_OP_CONSTANT);
    assert(constant->result);
    assert(constant->result->type->kind == IR_TYPE_I32);
    assert(constant->has_constant_value);
    assert(constant->constant_kind == IR_CONSTANT_SIGNED_INTEGER);
    assert(constant->constant_value.signed_integer == 42);

    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value == constant->result);

    /*
     * Verify generated IR.
     */
    assert(ir_verify_module(fixture.module, stderr));

    test_fixture_destroy(&fixture);
}

static void test_integer_addition_construction(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* semantic_function = test_add_function(
        &fixture,
        "main",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(semantic_function);

    /*
     * Create integer literals.
     */
    AstExpr* left = calloc(1, sizeof(AstExpr));
    AstExpr* right = calloc(1, sizeof(AstExpr));
    AstExpr* addition = calloc(1, sizeof(AstExpr));

    assert(left && right && addition);

    left->kind = AST_EXPR_INTEGER;
    left->integer_value = 20;

    right->kind = AST_EXPR_INTEGER;
    right->integer_value = 22;

    addition->kind = AST_EXPR_BINARY;
    addition->binary.op = AST_OP_ADD;
    addition->binary.left = left;
    addition->binary.right = right;

    /*
     * Register semantic expression information.
     */
    SemanticExpressionInfo* left_info = calloc(
        1,
        sizeof(SemanticExpressionInfo)
    );

    SemanticExpressionInfo* right_info = calloc(
        1,
        sizeof(SemanticExpressionInfo)
    );

    SemanticExpressionInfo* addition_info = calloc(
        1,
        sizeof(SemanticExpressionInfo)
    );

    assert(left_info && right_info && addition_info);

    left_info->expression = left;
    left_info->type = i32;
    left_info->next = right_info;

    right_info->expression = right;
    right_info->type = i32;
    right_info->next = addition_info;

    addition_info->expression = addition;
    addition_info->type = i32;

    fixture.model->expressions = left_info;

    /*
     * Create return statement.
     */
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = addition;

    statement_list->statement = return_statement;

    semantic_function->declaration->body->block.statements =
        statement_list;

    test_create_scope(
        &fixture,
        semantic_function,
        semantic_function->declaration->body,
        NULL
    );

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    /*
     * Inspect generated instructions.
     */
    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "main"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;

    assert(entry);

    IRInstruction* first = entry->first_instruction;
    assert(first);
    assert(first->opcode == IR_OP_CONSTANT);
    assert(first->constant_kind == IR_CONSTANT_SIGNED_INTEGER);
    assert(first->constant_value.signed_integer == 20);

    IRInstruction* second = first->next;
    assert(second);
    assert(second->opcode == IR_OP_CONSTANT);
    assert(second->constant_kind == IR_CONSTANT_SIGNED_INTEGER);
    assert(second->constant_value.signed_integer == 22);

    IRInstruction* addition_instruction = second->next;

    assert(addition_instruction);
    assert(addition_instruction == entry->last_instruction);
    assert(addition_instruction->opcode == IR_OP_ADD);
    assert(addition_instruction->result);
    assert(addition_instruction->result->type->kind == IR_TYPE_I32);

    assert(addition_instruction->operand_count == 2);
    assert(addition_instruction->operands[0] == first->result);
    assert(addition_instruction->operands[1] == second->result);

    /*
     * Check return value.
     */
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(
        entry->terminator->return_value ==
        addition_instruction->result
    );

    assert(ir_verify_module(fixture.module, stderr));

    test_fixture_destroy(&fixture);
}

/* =====================================================
   Function parameter expression tests
   ===================================================== */

static void test_function_parameter_addition(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* parameter_types[] = {
        i32,
        i32
    };

    const char* parameter_names[] = {
        "a",
        "b"
    };

    SemanticFunction* function = test_add_function(
        &fixture,
        "add",
        i32,
        true,
        parameter_types,
        parameter_names,
        2
    );

    assert(function);

    AstParameter* parameter_a =
        function->declaration->parameters;

    AstParameter* parameter_b =
        parameter_a->next;

    assert(parameter_a && parameter_b);

    AstExpr* identifier_a = calloc(1, sizeof(AstExpr));
    AstExpr* identifier_b = calloc(1, sizeof(AstExpr));
    AstExpr* addition = calloc(1, sizeof(AstExpr));

    assert(identifier_a && identifier_b && addition);

    identifier_a->kind = AST_EXPR_IDENTIFIER;
    identifier_a->identifier = test_copy_string("a");

    identifier_b->kind = AST_EXPR_IDENTIFIER;
    identifier_b->identifier = test_copy_string("b");

    addition->kind = AST_EXPR_BINARY;
    addition->binary.op = AST_OP_ADD;
    addition->binary.left = identifier_a;
    addition->binary.right = identifier_b;

    SemanticSymbol* symbol_a = calloc(1, sizeof(SemanticSymbol));
    SemanticSymbol* symbol_b = calloc(1, sizeof(SemanticSymbol));

    assert(symbol_a && symbol_b);

    symbol_a->kind = SEMANTIC_SYMBOL_PARAMETER;
    symbol_a->name = parameter_a->name;
    symbol_a->type = i32;
    symbol_a->parameter_declaration = parameter_a;

    symbol_b->kind = SEMANTIC_SYMBOL_PARAMETER;
    symbol_b->name = parameter_b->name;
    symbol_b->type = i32;
    symbol_b->parameter_declaration = parameter_b;

    SemanticExpressionInfo* info_a =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* info_b =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* info_add =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(info_a && info_b && info_add);

    info_a->expression = identifier_a;
    info_a->type = i32;
    info_a->resolved_symbol = symbol_a;
    info_a->next = info_b;

    info_b->expression = identifier_b;
    info_b->type = i32;
    info_b->resolved_symbol = symbol_b;
    info_b->next = info_add;

    info_add->expression = addition;
    info_add->type = i32;

    fixture.model->expressions = info_a;

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = addition;

    statement_list->statement = return_statement;

    function->declaration->body->block.statements =
        statement_list;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );
    
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "add"
    );

    assert(ir_function);
    assert(ir_function->parameter_count == 2);

    IRParameter* ir_a = ir_function->parameters;
    IRParameter* ir_b = ir_a->next;

    assert(ir_a && ir_b);
    assert(ir_a->value);
    assert(ir_b->value);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    IRInstruction* addition_instruction =
        entry->first_instruction;

    assert(addition_instruction);
    assert(addition_instruction == entry->last_instruction);

    assert(addition_instruction->opcode == IR_OP_ADD);
    assert(addition_instruction->operand_count == 2);

    assert(addition_instruction->operands[0] == ir_a->value);
    assert(addition_instruction->operands[1] == ir_b->value);

    assert(addition_instruction->result);
    assert(addition_instruction->result->type->kind == IR_TYPE_I32);

    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);

    assert(
        entry->terminator->return_value ==
        addition_instruction->result
    );

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Function parameter addition\n");

    test_fixture_destroy(&fixture);

    free(symbol_a);
    free(symbol_b);
}

static void test_function_parameter_return(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* parameter_types[] = {
        i32
    };

    const char* parameter_names[] = {
        "value"
    };

    SemanticFunction* function = test_add_function(
        &fixture,
        "identity",
        i32,
        true,
        parameter_types,
        parameter_names,
        1
    );

    assert(function);

    AstParameter* ast_parameter =
        function->declaration->parameters;

    AstExpr* identifier = calloc(1, sizeof(AstExpr));
    assert(identifier);

    identifier->kind = AST_EXPR_IDENTIFIER;
    identifier->identifier = test_copy_string("value");

    SemanticSymbol* symbol = calloc(1, sizeof(SemanticSymbol));
    assert(symbol);

    symbol->kind = SEMANTIC_SYMBOL_PARAMETER;
    symbol->name = ast_parameter->name;
    symbol->type = i32;
    symbol->parameter_declaration = ast_parameter;

    SemanticExpressionInfo* info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(info);

    info->expression = identifier;
    info->type = i32;
    info->resolved_symbol = symbol;

    fixture.model->expressions = info;

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    AstStmtList* statement_list = calloc(1, sizeof(AstStmtList));

    assert(return_statement && statement_list);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = identifier;

    statement_list->statement = return_statement;

    function->declaration->body->block.statements =
        statement_list;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "identity"
    );

    assert(ir_function);
    assert(ir_function->parameters);

    IRValue* parameter_value =
        ir_function->parameters->value;

    assert(parameter_value);

    IRBasicBlock* entry = ir_function->first_block;

    assert(entry);
    assert(entry->first_instruction == NULL);
    assert(entry->terminator);

    assert(entry->terminator->kind == IR_TERM_RETURN);

    assert(
        entry->terminator->return_value == parameter_value
    );

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Function parameter return\n");

    test_fixture_destroy(&fixture);

    free(symbol);
}

/* =====================================================
   Local variable construction tests
   ===================================================== */

static void test_local_variable_load_return(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "local_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    /*
     * let value = 42;
     */
    AstStmt* declaration = calloc(1, sizeof(AstStmt));
    assert(declaration);

    declaration->kind = AST_STMT_LET;
    declaration->variable.name = test_copy_string("value");

    AstExpr* initializer = calloc(1, sizeof(AstExpr));
    assert(initializer);

    initializer->kind = AST_EXPR_INTEGER;
    initializer->integer_value = 42;

    declaration->variable.initializer = initializer;

    /*
     * return value;
     */
    AstExpr* identifier = calloc(1, sizeof(AstExpr));
    assert(identifier);

    identifier->kind = AST_EXPR_IDENTIFIER;
    identifier->identifier = test_copy_string("value");

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    assert(return_statement);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = identifier;

    /*
     * Link statements.
     */
    AstStmtList* declaration_item =
        calloc(1, sizeof(AstStmtList));

    AstStmtList* return_item =
        calloc(1, sizeof(AstStmtList));

    assert(declaration_item && return_item);

    declaration_item->statement = declaration;
    declaration_item->next = return_item;

    return_item->statement = return_statement;

    body->block.statements = declaration_item;

    /*
     * Create semantic scope.
     */
    SemanticScope* scope = calloc(1, sizeof(SemanticScope));
    assert(scope);

    scope->owner_statement = body;
    scope->parent = fixture.model->global_scope;

    fixture.model->global_scope->first_child = scope;

    /*
     * Register semantic local symbol.
     */
    SemanticSymbol* symbol = calloc(1, sizeof(SemanticSymbol));
    assert(symbol);

    symbol->kind = SEMANTIC_SYMBOL_VARIABLE;
    symbol->name = declaration->variable.name;
    symbol->type = i32;
    symbol->is_mutable = true;
    symbol->declaration = declaration;
    symbol->scope = scope;

    scope->symbols = symbol;

    /*
     * Register expression information.
     */
    SemanticExpressionInfo* initializer_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    SemanticExpressionInfo* identifier_info =
        calloc(1, sizeof(SemanticExpressionInfo));

    assert(initializer_info && identifier_info);

    initializer_info->expression = initializer;
    initializer_info->type = i32;
    initializer_info->next = identifier_info;

    identifier_info->expression = identifier;
    identifier_info->type = i32;
    identifier_info->resolved_symbol = symbol;

    fixture.model->expressions = initializer_info;

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "local_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    /*
     * Expected instruction sequence:
     * ALLOCA -> CONSTANT -> STORE -> LOAD
     */
    IRInstruction* allocation = entry->first_instruction;
    assert(allocation);
    assert(allocation->opcode == IR_OP_ALLOCA);

    IRInstruction* constant = allocation->next;
    assert(constant);
    assert(constant->opcode == IR_OP_CONSTANT);

    IRInstruction* store = constant->next;
    assert(store);
    assert(store->opcode == IR_OP_STORE);

    IRInstruction* load = store->next;
    assert(load);
    assert(load->opcode == IR_OP_LOAD);

    assert(load->result);
    assert(load->result->type->kind == IR_TYPE_I32);

    assert(load->operands[0] == allocation->result);
    assert(store->operands[0] == allocation->result);

    assert(store->operands[1] == constant->result);
    assert(store->operands[1]->type->kind == IR_TYPE_I32);

    assert(entry->last_instruction == load);

    /*
     * Return must use the loaded value.
     */
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);

    assert(entry->terminator->return_value == load->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Local variable load and return\n");

    test_fixture_destroy(&fixture);
}

static void test_local_variable_assignment(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "assignment_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    AstStmt* declaration = calloc(1, sizeof(AstStmt));
    AstStmt* expression_statement = calloc(1, sizeof(AstStmt));
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));

    AstExpr* initial_value = calloc(1, sizeof(AstExpr));
    AstExpr* assignment = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_target = calloc(1, sizeof(AstExpr));
    AstExpr* assigned_value = calloc(1, sizeof(AstExpr));
    AstExpr* return_identifier = calloc(1, sizeof(AstExpr));

    assert(
        declaration &&
        expression_statement &&
        return_statement &&
        initial_value &&
        assignment &&
        assignment_target &&
        assigned_value &&
        return_identifier
    );

    declaration->kind = AST_STMT_LET;
    declaration->variable.name = test_copy_string("value");

    initial_value->kind = AST_EXPR_INTEGER;
    initial_value->integer_value = 10;

    declaration->variable.initializer = initial_value;

    assignment_target->kind = AST_EXPR_IDENTIFIER;
    assignment_target->identifier = test_copy_string("value");

    assigned_value->kind = AST_EXPR_INTEGER;
    assigned_value->integer_value = 20;

    assignment->kind = AST_EXPR_ASSIGN;
    assignment->binary.op = AST_OP_ASSIGN;
    assignment->binary.left = assignment_target;
    assignment->binary.right = assigned_value;

    expression_statement->kind = AST_STMT_EXPRESSION;
    expression_statement->expression_stmt.expression = assignment;

    return_identifier->kind = AST_EXPR_IDENTIFIER;
    return_identifier->identifier = test_copy_string("value");

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = return_identifier;

    test_append_statement(body, declaration);
    test_append_statement(body, expression_statement);
    test_append_statement(body, return_statement);

    SemanticScope* scope = test_create_scope(
        &fixture,
        function,
        body,
        NULL
    );

    SemanticSymbol* symbol = test_add_local_symbol(
        scope,
        declaration,
        i32,
        SEMANTIC_SYMBOL_VARIABLE,
        true
    );

    test_register_expression_info(
        &fixture,
        initial_value,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        assignment_target,
        i32,
        symbol
    );

    test_register_expression_info(
        &fixture,
        assigned_value,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        return_identifier,
        i32,
        symbol
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "assignment_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    IRInstruction* allocation = entry->first_instruction;
    IRInstruction* first_constant = allocation ? allocation->next : NULL;
    IRInstruction* first_store = first_constant ? first_constant->next : NULL;
    IRInstruction* second_constant = first_store ? first_store->next : NULL;
    IRInstruction* second_store = second_constant ? second_constant->next : NULL;
    IRInstruction* load = second_store ? second_store->next : NULL;

    assert(allocation && first_constant && first_store);
    assert(second_constant && second_store && load);

    assert(allocation->opcode == IR_OP_ALLOCA);

    assert(first_constant->opcode == IR_OP_CONSTANT);
    assert(first_constant->constant_value.signed_integer == 10);

    assert(first_store->opcode == IR_OP_STORE);
    assert(first_store->operands[0] == allocation->result);
    assert(first_store->operands[1] == first_constant->result);

    assert(second_constant->opcode == IR_OP_CONSTANT);
    assert(second_constant->constant_value.signed_integer == 20);

    assert(second_store->opcode == IR_OP_STORE);
    assert(second_store->operands[0] == allocation->result);
    assert(second_store->operands[1] == second_constant->result);

    assert(load->opcode == IR_OP_LOAD);
    assert(load->operands[0] == allocation->result);
    assert(load->next == NULL);

    assert(entry->terminator);
    assert(entry->terminator->return_value == load->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Local variable assignment\n");

    test_fixture_destroy(&fixture);
}

static void test_nested_scope_shadowing(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "scope_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    AstStmt* outer_declaration = calloc(1, sizeof(AstStmt));
    AstStmt* inner_block = calloc(1, sizeof(AstStmt));
    AstStmt* inner_declaration = calloc(1, sizeof(AstStmt));
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));

    AstExpr* outer_initializer = calloc(1, sizeof(AstExpr));
    AstExpr* inner_initializer = calloc(1, sizeof(AstExpr));
    AstExpr* return_identifier = calloc(1, sizeof(AstExpr));

    assert(
        outer_declaration &&
        inner_block &&
        inner_declaration &&
        return_statement &&
        outer_initializer &&
        inner_initializer &&
        return_identifier
    );

    outer_declaration->kind = AST_STMT_LET;
    outer_declaration->variable.name = test_copy_string("value");

    outer_initializer->kind = AST_EXPR_INTEGER;
    outer_initializer->integer_value = 10;

    outer_declaration->variable.initializer = outer_initializer;

    inner_block->kind = AST_STMT_BLOCK;

    inner_declaration->kind = AST_STMT_LET;
    inner_declaration->variable.name = test_copy_string("value");

    inner_initializer->kind = AST_EXPR_INTEGER;
    inner_initializer->integer_value = 20;

    inner_declaration->variable.initializer = inner_initializer;

    test_append_statement(inner_block, inner_declaration);

    return_identifier->kind = AST_EXPR_IDENTIFIER;
    return_identifier->identifier = test_copy_string("value");

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = return_identifier;

    test_append_statement(body, outer_declaration);
    test_append_statement(body, inner_block);
    test_append_statement(body, return_statement);

    SemanticScope* outer_scope = test_create_scope(
        &fixture,
        function,
        body,
        NULL
    );

    SemanticScope* inner_scope = test_create_scope(
        &fixture,
        function,
        inner_block,
        outer_scope
    );

    SemanticSymbol* outer_symbol = test_add_local_symbol(
        outer_scope,
        outer_declaration,
        i32,
        SEMANTIC_SYMBOL_VARIABLE,
        true
    );

    test_add_local_symbol(
        inner_scope,
        inner_declaration,
        i32,
        SEMANTIC_SYMBOL_VARIABLE,
        true
    );

    test_register_expression_info(
        &fixture,
        outer_initializer,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        inner_initializer,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        return_identifier,
        i32,
        outer_symbol
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "scope_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    IRInstruction* instruction = entry->first_instruction;

    assert(instruction && instruction->opcode == IR_OP_ALLOCA);
    IRValue* outer_address = instruction->result;

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_CONSTANT);
    assert(instruction->constant_value.signed_integer == 10);

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_STORE);

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_ALLOCA);

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_CONSTANT);
    assert(instruction->constant_value.signed_integer == 20);

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_STORE);

    instruction = instruction->next;
    assert(instruction && instruction->opcode == IR_OP_LOAD);

    assert(instruction->operands[0] == outer_address);
    assert(instruction->next == NULL);

    assert(entry->terminator);
    assert(entry->terminator->return_value == instruction->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Nested scopes and variable shadowing\n");

    test_fixture_destroy(&fixture);
}

static void test_comparison_and_logical_operations(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* boolean = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_BOOL,
        0,
        false
    );

    SemanticType* parameter_types[] = {
        i32
    };

    const char* parameter_names[] = {
        "x"
    };

    SemanticFunction* function = test_add_function(
        &fixture,
        "logical_test",
        boolean,
        true,
        parameter_types,
        parameter_names,
        1
    );

    assert(function);

    AstParameter* parameter = function->declaration->parameters;
    assert(parameter);

    SemanticSymbol* parameter_symbol = calloc(
        1,
        sizeof(SemanticSymbol)
    );

    assert(parameter_symbol);

    parameter_symbol->kind = SEMANTIC_SYMBOL_PARAMETER;
    parameter_symbol->name = parameter->name;
    parameter_symbol->type = i32;
    parameter_symbol->parameter_declaration = parameter;

    AstExpr* identifier_greater = calloc(1, sizeof(AstExpr));
    AstExpr* literal_ten = calloc(1, sizeof(AstExpr));
    AstExpr* greater = calloc(1, sizeof(AstExpr));

    AstExpr* identifier_equal = calloc(1, sizeof(AstExpr));
    AstExpr* literal_zero = calloc(1, sizeof(AstExpr));
    AstExpr* equal = calloc(1, sizeof(AstExpr));

    AstExpr* logical_not = calloc(1, sizeof(AstExpr));
    AstExpr* logical_and = calloc(1, sizeof(AstExpr));

    assert(
        identifier_greater &&
        literal_ten &&
        greater &&
        identifier_equal &&
        literal_zero &&
        equal &&
        logical_not &&
        logical_and
    );

    identifier_greater->kind = AST_EXPR_IDENTIFIER;
    identifier_greater->identifier = test_copy_string("x");

    literal_ten->kind = AST_EXPR_INTEGER;
    literal_ten->integer_value = 10;

    greater->kind = AST_EXPR_BINARY;
    greater->binary.op = AST_OP_GREATER;
    greater->binary.left = identifier_greater;
    greater->binary.right = literal_ten;

    identifier_equal->kind = AST_EXPR_IDENTIFIER;
    identifier_equal->identifier = test_copy_string("x");

    literal_zero->kind = AST_EXPR_INTEGER;
    literal_zero->integer_value = 0;

    equal->kind = AST_EXPR_BINARY;
    equal->binary.op = AST_OP_EQUAL;
    equal->binary.left = identifier_equal;
    equal->binary.right = literal_zero;

    logical_not->kind = AST_EXPR_UNARY;
    logical_not->unary.op = AST_OP_NOT;
    logical_not->unary.operand = equal;

    logical_and->kind = AST_EXPR_BINARY;
    logical_and->binary.op = AST_OP_LOGICAL_AND;
    logical_and->binary.left = greater;
    logical_and->binary.right = logical_not;

    test_register_expression_info(
        &fixture,
        identifier_greater,
        i32,
        parameter_symbol
    );

    test_register_expression_info(
        &fixture,
        literal_ten,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        greater,
        boolean,
        NULL
    );

    test_register_expression_info(
        &fixture,
        identifier_equal,
        i32,
        parameter_symbol
    );

    test_register_expression_info(
        &fixture,
        literal_zero,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        equal,
        boolean,
        NULL
    );

    test_register_expression_info(
        &fixture,
        logical_not,
        boolean,
        NULL
    );

    test_register_expression_info(
        &fixture,
        logical_and,
        boolean,
        NULL
    );

    AstStmt* return_statement = calloc(1, sizeof(AstStmt));
    assert(return_statement);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = logical_and;

    test_append_statement(
        function->declaration->body,
        return_statement
    );

    test_create_scope(
        &fixture,
        function,
        function->declaration->body,
        NULL
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "logical_test"
    );

    assert(ir_function);
    assert(ir_function->return_type->kind == IR_TYPE_BOOL);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    IRInstruction* constant_ten = entry->first_instruction;
    assert(constant_ten);
    assert(constant_ten->opcode == IR_OP_CONSTANT);

    IRInstruction* greater_instruction = constant_ten->next;
    assert(greater_instruction);
    assert(greater_instruction->opcode == IR_OP_GREATER);
    assert(greater_instruction->result->type->kind == IR_TYPE_BOOL);

    IRInstruction* constant_zero = greater_instruction->next;
    assert(constant_zero);
    assert(constant_zero->opcode == IR_OP_CONSTANT);

    IRInstruction* equal_instruction = constant_zero->next;
    assert(equal_instruction);
    assert(equal_instruction->opcode == IR_OP_EQUAL);
    assert(equal_instruction->result->type->kind == IR_TYPE_BOOL);

    IRInstruction* not_instruction = equal_instruction->next;
    assert(not_instruction);
    assert(not_instruction->opcode == IR_OP_LOGICAL_NOT);

    IRInstruction* and_instruction = not_instruction->next;
    assert(and_instruction);
    assert(and_instruction->opcode == IR_OP_LOGICAL_AND);
    assert(and_instruction->result->type->kind == IR_TYPE_BOOL);
    assert(and_instruction->next == NULL);

    assert(entry->terminator);
    assert(entry->terminator->return_value == and_instruction->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] Comparisons and logical operations\n");

    test_fixture_destroy(&fixture);
}

static AstExpr* test_if_boolean(
    IRBuilderTestFixture* fixture,
    SemanticType* boolean,
    bool value
) {
    AstExpr* expression = calloc(1, sizeof(AstExpr));
    assert(expression);

    expression->kind = AST_EXPR_BOOLEAN;
    expression->boolean_value = value;

    test_register_expression_info(
        fixture,
        expression,
        boolean,
        NULL
    );

    return expression;
}

static AstExpr* test_if_integer(
    IRBuilderTestFixture* fixture,
    SemanticType* i32,
    long long value
) {
    AstExpr* expression = calloc(1, sizeof(AstExpr));
    assert(expression);

    expression->kind = AST_EXPR_INTEGER;
    expression->integer_value = value;

    test_register_expression_info(
        fixture,
        expression,
        i32,
        NULL
    );

    return expression;
}

static AstStmt* test_if_return(
    IRBuilderTestFixture* fixture,
    SemanticType* i32,
    long long value
) {
    AstStmt* statement = calloc(1, sizeof(AstStmt));
    assert(statement);

    statement->kind = AST_STMT_RETURN;
    statement->return_stmt.value = test_if_integer(
        fixture,
        i32,
        value
    );

    return statement;
}

static AstStmt* test_if_node(
    IRBuilderTestFixture* fixture,
    SemanticType* boolean,
    bool condition_value,
    AstStmt* then_branch,
    AstStmt* else_branch
) {
    AstStmt* statement = calloc(1, sizeof(AstStmt));
    assert(statement);

    statement->kind = AST_STMT_IF;
    statement->if_stmt.condition = test_if_boolean(
        fixture,
        boolean,
        condition_value
    );

    statement->if_stmt.then_branch = then_branch;
    statement->if_stmt.else_branch = else_branch;

    return statement;
}

static AstStmt* test_if_empty_block(void) {
    AstStmt* block = calloc(1, sizeof(AstStmt));
    assert(block);

    block->kind = AST_STMT_BLOCK;

    return block;
}

static size_t test_if_block_count(
    IRFunction* function
) {
    size_t count = 0;

    for (IRBasicBlock* block = function->first_block;
         block;
         block = block->next) {
        count++;
    }

    return count;
}

static void test_if_else_case(int case_id) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* boolean = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_BOOL,
        0,
        false
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "if_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    AstStmt* root_if = NULL;
    AstStmt* then_block = NULL;
    AstStmt* else_block = NULL;

    /*
     * Case 1:
     * if without else.
     */
    if (case_id == 1) {
        root_if = test_if_node(
            &fixture,
            boolean,
            true,
            test_if_return(&fixture, i32, 10),
            NULL
        );

        test_append_statement(body, root_if);

        test_append_statement(
            body,
            test_if_return(&fixture, i32, 20)
        );
    }

    /*
     * Case 2:
     * Both branches continue to merge.
     */
    else if (case_id == 2) {
        then_block = test_if_empty_block();
        else_block = test_if_empty_block();

        root_if = test_if_node(
            &fixture,
            boolean,
            true,
            then_block,
            else_block
        );

        test_append_statement(body, root_if);

        test_append_statement(
            body,
            test_if_return(&fixture, i32, 30)
        );
    }

    /*
     * Case 3:
     * Then branch returns, else continues.
     */
    else if (case_id == 3) {
        else_block = test_if_empty_block();

        root_if = test_if_node(
            &fixture,
            boolean,
            true,
            test_if_return(&fixture, i32, 40),
            else_block
        );

        test_append_statement(body, root_if);

        test_append_statement(
            body,
            test_if_return(&fixture, i32, 50)
        );
    }

    /*
     * Case 4:
     * Both branches return.
     */
    else if (case_id == 4) {
        root_if = test_if_node(
            &fixture,
            boolean,
            true,
            test_if_return(&fixture, i32, 60),
            test_if_return(&fixture, i32, 70)
        );

        test_append_statement(body, root_if);
    }

    /*
     * Case 5:
     * Nested if/else.
     */
    else if (case_id == 5) {
        AstStmt* inner_if = test_if_node(
            &fixture,
            boolean,
            false,
            test_if_return(&fixture, i32, 80),
            test_if_return(&fixture, i32, 90)
        );

        root_if = test_if_node(
            &fixture,
            boolean,
            true,
            inner_if,
            test_if_return(&fixture, i32, 100)
        );

        test_append_statement(body, root_if);
    }

    assert(root_if);

    /*
     * Create root semantic scope.
     */
    SemanticScope* root_scope = test_create_scope(
        &fixture,
        function,
        body,
        NULL
    );

    assert(root_scope);

    /*
     * Empty branch blocks need their own scopes.
     */
    if (then_block) {
        assert(test_create_scope(
            &fixture,
            function,
            then_block,
            root_scope
        ));
    }

    if (else_block) {
        assert(test_create_scope(
            &fixture,
            function,
            else_block,
            root_scope
        ));
    }

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(
        fixture.builder
    ));

    assert(ir_builder_build_function_entries(
        fixture.builder
    ));

    assert(ir_builder_build_function_bodies(
        fixture.builder
    ));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "if_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;

    assert(entry);
    assert(strcmp(entry->name, "entry") == 0);

    /*
     * Entry must conditionally branch.
     */
    assert(entry->terminator);
    assert(
        entry->terminator->kind ==
        IR_TERM_CONDITIONAL_BRANCH
    );

    assert(entry->terminator->condition);
    assert(
        entry->terminator->condition->type->kind ==
        IR_TYPE_BOOL
    );

    assert(entry->terminator->true_target);
    assert(entry->terminator->false_target);

    /*
     * Case-specific CFG validation.
     */
    if (case_id == 1) {
        assert(test_if_block_count(ir_function) == 3);

        IRBasicBlock* then_ir =
            entry->terminator->true_target;

        IRBasicBlock* merge_ir =
            entry->terminator->false_target;

        assert(then_ir != merge_ir);

        assert(then_ir->terminator);
        assert(
            then_ir->terminator->kind ==
            IR_TERM_RETURN
        );

        assert(merge_ir->terminator);
        assert(
            merge_ir->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    else if (case_id == 2) {
        assert(test_if_block_count(ir_function) == 4);

        IRBasicBlock* then_ir =
            entry->terminator->true_target;

        IRBasicBlock* else_ir =
            entry->terminator->false_target;

        assert(then_ir != else_ir);

        assert(then_ir->terminator);
        assert(
            then_ir->terminator->kind ==
            IR_TERM_BRANCH
        );

        assert(else_ir->terminator);
        assert(
            else_ir->terminator->kind ==
            IR_TERM_BRANCH
        );

        assert(
            then_ir->terminator->target ==
            else_ir->terminator->target
        );

        assert(
            then_ir->terminator->target != NULL
        );

        assert(
            then_ir->terminator->target->terminator
        );

        assert(
            then_ir->terminator->target->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    else if (case_id == 3) {
        assert(test_if_block_count(ir_function) == 4);

        IRBasicBlock* then_ir =
            entry->terminator->true_target;

        IRBasicBlock* else_ir =
            entry->terminator->false_target;

        assert(then_ir->terminator);
        assert(
            then_ir->terminator->kind ==
            IR_TERM_RETURN
        );

        assert(else_ir->terminator);
        assert(
            else_ir->terminator->kind ==
            IR_TERM_BRANCH
        );

        assert(else_ir->terminator->target);
        assert(
            else_ir->terminator->target->terminator
        );

        assert(
            else_ir->terminator->target->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    else if (case_id == 4) {
        assert(test_if_block_count(ir_function) == 3);

        IRBasicBlock* then_ir =
            entry->terminator->true_target;

        IRBasicBlock* else_ir =
            entry->terminator->false_target;

        assert(then_ir->terminator);
        assert(
            then_ir->terminator->kind ==
            IR_TERM_RETURN
        );

        assert(else_ir->terminator);
        assert(
            else_ir->terminator->kind ==
            IR_TERM_RETURN
        );

        assert(ir_function->last_block == else_ir);
    }

    else if (case_id == 5) {
        assert(test_if_block_count(ir_function) == 5);

        IRBasicBlock* outer_then =
            entry->terminator->true_target;

        IRBasicBlock* outer_else =
            entry->terminator->false_target;

        assert(outer_then->terminator);
        assert(
            outer_then->terminator->kind ==
            IR_TERM_CONDITIONAL_BRANCH
        );

        assert(outer_else->terminator);
        assert(
            outer_else->terminator->kind ==
            IR_TERM_RETURN
        );

        IRBasicBlock* inner_then =
            outer_then->terminator->true_target;

        IRBasicBlock* inner_else =
            outer_then->terminator->false_target;

        assert(inner_then->terminator);
        assert(
            inner_then->terminator->kind ==
            IR_TERM_RETURN
        );

        assert(inner_else->terminator);
        assert(
            inner_else->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    /*
     * Verify the complete module.
     */
    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] if/else case %d\n", case_id);

    test_fixture_destroy(&fixture);
}

static AstStmt* test_while_node(
    AstExpr* condition,
    AstStmt* loop_body
) {
    AstStmt* statement = calloc(1, sizeof(AstStmt));
    assert(statement);

    statement->kind = AST_STMT_WHILE;
    statement->while_stmt.condition = condition;
    statement->while_stmt.body = loop_body;

    return statement;
}

static void test_while_case(int case_id) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* boolean = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_BOOL,
        0,
        false
    );

    SemanticFunction* function = test_add_function(
        &fixture,
        "while_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* root = function->declaration->body;
    AstStmt* loop_body = NULL;
    AstStmt* loop = NULL;

    if (case_id == 1) {
        /*
         * Basic while with an empty body.
         */
        loop_body = test_if_empty_block();

        loop = test_while_node(
            test_if_boolean(&fixture, boolean, true),
            loop_body
        );

        test_append_statement(root, loop);

        test_append_statement(
            root,
            test_if_return(&fixture, i32, 10)
        );

        SemanticScope* root_scope = test_create_scope(
            &fixture,
            function,
            root,
            NULL
        );

        test_create_scope(
            &fixture,
            function,
            loop_body,
            root_scope
        );
    }

    else if (case_id == 2) {
        /*
         * Return from inside the loop body.
         */
        loop_body = test_if_return(
            &fixture,
            i32,
            20
        );

        loop = test_while_node(
            test_if_boolean(&fixture, boolean, true),
            loop_body
        );

        test_append_statement(root, loop);

        test_append_statement(
            root,
            test_if_return(&fixture, i32, 30)
        );

        test_create_scope(
            &fixture,
            function,
            root,
            NULL
        );
    }

    else if (case_id == 3) {
        /*
         * Nested while loops.
         */
        AstStmt* inner_body = test_if_empty_block();

        AstStmt* inner_loop = test_while_node(
            test_if_boolean(&fixture, boolean, true),
            inner_body
        );

        loop_body = test_if_empty_block();

        test_append_statement(
            loop_body,
            inner_loop
        );

        loop = test_while_node(
            test_if_boolean(&fixture, boolean, true),
            loop_body
        );

        test_append_statement(root, loop);

        test_append_statement(
            root,
            test_if_return(&fixture, i32, 40)
        );

        SemanticScope* root_scope = test_create_scope(
            &fixture,
            function,
            root,
            NULL
        );

        SemanticScope* outer_scope = test_create_scope(
            &fixture,
            function,
            loop_body,
            root_scope
        );

        test_create_scope(
            &fixture,
            function,
            inner_body,
            outer_scope
        );
    }

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "while_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_BRANCH);

    IRBasicBlock* condition_block =
        entry->terminator->target;

    assert(condition_block);
    assert(condition_block->terminator);
    assert(
        condition_block->terminator->kind ==
        IR_TERM_CONDITIONAL_BRANCH
    );

    IRBasicBlock* body_block =
        condition_block->terminator->true_target;

    IRBasicBlock* exit_block =
        condition_block->terminator->false_target;

    assert(body_block);
    assert(exit_block);

    assert(body_block != exit_block);
    assert(body_block->terminator);

    if (case_id == 2) {
        /*
         * A return inside the loop must not create
         * a backedge to the condition block.
         */
        assert(
            body_block->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    else if (case_id == 3) {
        /*
         * The outer body enters the inner loop.
         */
        assert(
            body_block->terminator->kind ==
            IR_TERM_BRANCH
        );

        IRBasicBlock* inner_condition_block =
            body_block->terminator->target;

        assert(inner_condition_block);
        assert(inner_condition_block->terminator);

        assert(
            inner_condition_block->terminator->kind ==
            IR_TERM_CONDITIONAL_BRANCH
        );

        IRBasicBlock* inner_body_block =
            inner_condition_block->terminator->true_target;

        IRBasicBlock* inner_exit_block =
            inner_condition_block->terminator->false_target;

        assert(inner_body_block);
        assert(inner_exit_block);

        /*
         * Inner body returns to inner condition.
         */
        assert(inner_body_block->terminator);
        assert(
            inner_body_block->terminator->kind ==
            IR_TERM_BRANCH
        );
        assert(
            inner_body_block->terminator->target ==
            inner_condition_block
        );

        /*
         * Inner exit returns to outer condition.
         */
        assert(inner_exit_block->terminator);
        assert(
            inner_exit_block->terminator->kind ==
            IR_TERM_BRANCH
        );
        assert(
            inner_exit_block->terminator->target ==
            condition_block
        );
    }

    else {
        /*
         * A normal loop body returns to its condition.
         */
        assert(
            body_block->terminator->kind ==
            IR_TERM_BRANCH
        );

        assert(
            body_block->terminator->target ==
            condition_block
        );
    }

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] while case %d\n", case_id);

    test_fixture_destroy(&fixture);
}


static AstStmt* test_for_node(
    const char* variable,
    AstExpr* iterable,
    AstStmt* loop_body
) {
    AstStmt* statement = calloc(1, sizeof(AstStmt));
    assert(statement);

    statement->kind = AST_STMT_FOR;
    statement->for_stmt.variable = test_copy_string(variable);
    assert(statement->for_stmt.variable);

    statement->for_stmt.iterable = iterable;
    statement->for_stmt.body = loop_body;

    return statement;
}


static SemanticSymbol* test_add_for_loop_symbol(
    SemanticScope* scope,
    const char* name,
    SemanticType* type
) {
    SemanticSymbol* symbol = calloc(1, sizeof(SemanticSymbol));
    assert(symbol);

    symbol->kind = SEMANTIC_SYMBOL_LOOP_VARIABLE;
    symbol->name = test_copy_string(name);
    symbol->type = type;
    symbol->is_mutable = false;
    symbol->scope = scope;

    symbol->next = scope->symbols;
    scope->symbols = symbol;

    return symbol;
}

static const char* test_terminator_kind_name(IRTerminatorKind kind) {
    switch (kind) {
        case IR_TERM_BRANCH:
            return "BRANCH";
        case IR_TERM_CONDITIONAL_BRANCH:
            return "COND_BRANCH";
        case IR_TERM_RETURN:
            return "RETURN";
        default:
            return "OTHER";
    }
}

static void test_dump_cfg_and_values(
    IRFunction* ir_function,
    const char* label
) {
    fprintf(stderr, "\n========== %s CFG ==========\n", label);

    for (
        IRBasicBlock* block = ir_function->first_block;
        block;
        block = block->next
    ) {
        fprintf(stderr, "BLOCK %s (%p)", block->name ? block->name : "<anon>", (void*)block);

        if (!block->terminator) {
            fprintf(stderr, " -> TERM=<none>\n");
        } else if (block->terminator->kind == IR_TERM_CONDITIONAL_BRANCH) {
            fprintf(
                stderr,
                " -> COND_BRANCH cond=%p true=%s (%p) false=%s (%p)\n",
                (void*)block->terminator->condition,
                block->terminator->true_target && block->terminator->true_target->name
                    ? block->terminator->true_target->name
                    : "<null>",
                (void*)block->terminator->true_target,
                block->terminator->false_target && block->terminator->false_target->name
                    ? block->terminator->false_target->name
                    : "<null>",
                (void*)block->terminator->false_target
            );
        } else if (block->terminator->kind == IR_TERM_BRANCH) {
            fprintf(
                stderr,
                " -> BRANCH target=%s (%p)\n",
                block->terminator->target && block->terminator->target->name
                    ? block->terminator->target->name
                    : "<null>",
                (void*)block->terminator->target
            );
        } else {
            fprintf(
                stderr,
                " -> %s val=%p\n",
                test_terminator_kind_name(block->terminator->kind),
                (void*)block->terminator->return_value
            );
        }

        for (
            IRInstruction* ins = block->first_instruction;
            ins;
            ins = ins->next
        ) {
            fprintf(
                stderr,
                "  ins=%p op=%d res=%p operands=[",
                (void*)ins,
                (int)ins->opcode,
                (void*)ins->result
            );
            for (size_t i = 0; i < ins->operand_count; i++) {
                fprintf(
                    stderr,
                    "%s%p",
                    i == 0 ? "" : ",",
                    (void*)ins->operands[i]
                );
            }
            fprintf(stderr, "]\n");
        }
    }

    fprintf(stderr, "========== END %s CFG ==========\n", label);
}

static void test_for_case(int case_id) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* array_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_ARRAY,
        0,
        false
    );

    array_type->element_type = i32;
    array_type->array_size = 3;

    SemanticFunction* function = test_add_function(
        &fixture,
        "for_test",
        i32,
        true,
        &array_type,
        (const char*[]){"values"},
        1
    );

    assert(function);

    AstStmt* root = function->declaration->body;

    AstExpr* iterable = calloc(1, sizeof(AstExpr));
    assert(iterable);

    iterable->kind = AST_EXPR_IDENTIFIER;
    iterable->identifier = test_copy_string("values");

    SemanticScope* root_scope = test_create_scope(
        &fixture,
        function,
        root,
        NULL
    );

    SemanticSymbol* parameter_symbol = calloc(
        1,
        sizeof(SemanticSymbol)
    );
    assert(parameter_symbol);

    parameter_symbol->kind = SEMANTIC_SYMBOL_PARAMETER;
    parameter_symbol->name = "values";
    parameter_symbol->type = array_type;
    parameter_symbol->scope = root_scope;

    root_scope->symbols = parameter_symbol;

    test_register_expression_info(
        &fixture,
        iterable,
        array_type,
        parameter_symbol
    );

    AstStmt* loop_body = NULL;

    if (case_id == 1) {
        loop_body = test_if_empty_block();
    }

    else if (case_id == 2) {
        loop_body = test_if_return(
            &fixture,
            i32,
            20
        );
    }

    else {
        AstStmt* inner_body = test_if_empty_block();

        AstExpr* inner_iterable = calloc(
            1,
            sizeof(AstExpr)
        );
        assert(inner_iterable);

        inner_iterable->kind = AST_EXPR_IDENTIFIER;
        inner_iterable->identifier =
            test_copy_string("values");

        test_register_expression_info(
            &fixture,
            inner_iterable,
            array_type,
            parameter_symbol
        );

        AstStmt* inner_loop = test_for_node(
            "inner",
            inner_iterable,
            inner_body
        );

        loop_body = test_if_empty_block();

        test_append_statement(
            loop_body,
            inner_loop
        );
    }

    AstStmt* loop = test_for_node(
        "value",
        iterable,
        loop_body
    );

    test_append_statement(root, loop);

    if (case_id == 3) {
        SemanticScope* outer_scope = test_create_scope(
            &fixture,
            function,
            loop,
            root_scope
        );

        test_add_for_loop_symbol(
            outer_scope,
            "value",
            i32
        );

        SemanticScope* loop_body_scope = test_create_scope(
            &fixture,
            function,
            loop_body,
            outer_scope
        );

        AstStmt* inner_loop =
            loop_body->block.statements->statement;

        SemanticScope* inner_scope = test_create_scope(
            &fixture,
            function,
            inner_loop,
            loop_body_scope
        );

        test_add_for_loop_symbol(
            inner_scope,
            "inner",
            i32
        );

        test_create_scope(
            &fixture,
            function,
            inner_loop->for_stmt.body,
            inner_scope
        );
    }

    else {
        SemanticScope* loop_scope = test_create_scope(
            &fixture,
            function,
            loop,
            root_scope
        );

        test_add_for_loop_symbol(
            loop_scope,
            "value",
            i32
        );

        if (loop_body->kind == AST_STMT_BLOCK) {
            test_create_scope(
                &fixture,
                function,
                loop_body,
                loop_scope
            );
        }
    }

    test_append_statement(
        root,
        test_if_return(&fixture, i32, 10)
    );

    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "for_test"
    );

    if (case_id == 2) {
        test_dump_cfg_and_values(ir_function, "FOR CASE 2 (PRE-ASSERT)");
    }

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_BRANCH);

    IRBasicBlock* condition_block = entry->terminator->target;
    assert(condition_block);
    assert(condition_block->terminator);

    assert(
        condition_block->terminator->kind ==
        IR_TERM_CONDITIONAL_BRANCH
    );

    IRBasicBlock* body_block =
        condition_block->terminator->true_target;

    IRBasicBlock* exit_block =
        condition_block->terminator->false_target;

    assert(body_block);
    assert(exit_block);
    assert(body_block != exit_block);

    if (case_id == 2) {
        assert(body_block->terminator);
        assert(
            body_block->terminator->kind ==
            IR_TERM_RETURN
        );
    }

    else if (case_id == 3) {
        assert(body_block->terminator);
        assert(
            body_block->terminator->kind ==
            IR_TERM_BRANCH
        );

        IRBasicBlock* inner_condition =
            body_block->terminator->target;

        assert(inner_condition);
        assert(inner_condition->terminator);
        assert(
            inner_condition->terminator->kind ==
            IR_TERM_CONDITIONAL_BRANCH
        );
    }

    else {
        assert(body_block->terminator);
        assert(
            body_block->terminator->kind ==
            IR_TERM_BRANCH
        );

        IRBasicBlock* step_block =
            body_block->terminator->target;

        assert(step_block);
        assert(step_block != condition_block);

        assert(step_block->terminator);
        assert(
            step_block->terminator->kind ==
            IR_TERM_BRANCH
        );

        assert(
            step_block->terminator->target ==
            condition_block
        );
    }

    if (case_id == 3) {

        test_dump_cfg_and_values(ir_function, "FOR CASE 3");        

        for (
            IRBasicBlock* block = ir_function->first_block;
            block;
            block = block->next
        ) {
            for (
                IRInstruction* instruction = block->first_instruction;
                instruction;
                instruction = instruction->next
            ) {
                for (size_t i = 0; i < instruction->operand_count; i++) {
                    IRValue* operand = instruction->operands[i];

                    fprintf(
                        stderr,
                        "    operand[%zu]=%p kind=%d\n",
                        i,
                        (void*)operand,
                        operand ? (int)operand->kind : -1
                    );
                }
            }
        }
    }

    //test_dump_cfg_and_values(ir_function, "FOR CASE 3");

    fprintf(stderr, "[DEBUG] about to verify for case %d\n", case_id);
    fflush(stderr);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] for case %d\n", case_id);

    test_fixture_destroy(&fixture);
}

/* =====================================================
   CALL expression tests
   ===================================================== */

static AstExpr* test_call_integer(
    IRBuilderTestFixture* fixture,
    SemanticType* type,
    long long value
) {
    AstExpr* expression = calloc(1, sizeof(AstExpr));
    assert(expression);

    expression->kind = AST_EXPR_INTEGER;
    expression->integer_value = value;

    test_register_expression_info(
        fixture,
        expression,
        type,
        NULL
    );

    return expression;
}

static AstExpr* test_call_expression(
    IRBuilderTestFixture* fixture,
    SemanticFunction* function,
    SemanticType* return_type,
    AstExpr** arguments,
    size_t argument_count
) {
    AstExpr* expression = calloc(1, sizeof(AstExpr));
    AstExpr* callee = calloc(1, sizeof(AstExpr));

    assert(expression && callee);

    callee->kind = AST_EXPR_IDENTIFIER;
    callee->identifier = test_copy_string(function->name);

    expression->kind = AST_EXPR_CALL;
    expression->call.callee = callee;
    expression->call.arguments = arguments;
    expression->call.argument_count = argument_count;

    test_register_expression_info(
        fixture,
        expression,
        return_type,
        NULL
    );

    fixture->model->expressions->resolved_function = function;

    return expression;
}

static void test_call_case(int case_id) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* callee = NULL;
    SemanticFunction* inner_callee = NULL;

    if (case_id == 1) {
        callee = test_add_function(
            &fixture,
            "call_zero",
            i32,
            false,
            NULL,
            NULL,
            0
        );
    }

    else if (case_id == 2) {
        SemanticType* parameter_types[] = {i32};
        const char* parameter_names[] = {"value"};

        callee = test_add_function(
            &fixture,
            "call_one",
            i32,
            false,
            parameter_types,
            parameter_names,
            1
        );
    }

    else if (case_id == 3) {
        SemanticType* parameter_types[] = {i32, i32};
        const char* parameter_names[] = {"first", "second"};

        callee = test_add_function(
            &fixture,
            "call_two",
            i32,
            false,
            parameter_types,
            parameter_names,
            2
        );
    }

    else if (case_id == 4) {
        inner_callee = test_add_function(
            &fixture,
            "call_inner",
            i32,
            false,
            NULL,
            NULL,
            0
        );

        SemanticType* parameter_types[] = {i32};
        const char* parameter_names[] = {"value"};

        callee = test_add_function(
            &fixture,
            "call_outer",
            i32,
            false,
            parameter_types,
            parameter_names,
            1
        );
    }

    assert(callee);

    SemanticFunction* caller = test_add_function(
        &fixture,
        "call_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(caller);

    AstExpr* call = NULL;

    if (case_id == 1) {
        call = test_call_expression(
            &fixture,
            callee,
            i32,
            NULL,
            0
        );
    }

    else if (case_id == 2) {
        AstExpr** arguments = calloc(1, sizeof(AstExpr*));
        assert(arguments);

        arguments[0] = test_call_integer(
            &fixture,
            i32,
            10
        );

        call = test_call_expression(
            &fixture,
            callee,
            i32,
            arguments,
            1
        );
    }

    else if (case_id == 3) {
        AstExpr** arguments = calloc(2, sizeof(AstExpr*));
        assert(arguments);

        arguments[0] = test_call_integer(
            &fixture,
            i32,
            10
        );

        arguments[1] = test_call_integer(
            &fixture,
            i32,
            20
        );

        call = test_call_expression(
            &fixture,
            callee,
            i32,
            arguments,
            2
        );
    }

    else {
        AstExpr* inner_call = test_call_expression(
            &fixture,
            inner_callee,
            i32,
            NULL,
            0
        );

        AstExpr** arguments = calloc(1, sizeof(AstExpr*));
        assert(arguments);

        arguments[0] = inner_call;

        call = test_call_expression(
            &fixture,
            callee,
            i32,
            arguments,
            1
        );
    }

    AstStmt* return_statement = calloc(
        1,
        sizeof(AstStmt)
    );
    assert(return_statement);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = call;

    test_append_statement(
        caller->declaration->body,
        return_statement
    );

    SemanticScope* root_scope = test_create_scope(
        &fixture,
        caller,
        caller->declaration->body,
        NULL
    );

    assert(root_scope);

    assert(ir_builder_build_function_signatures(
        fixture.builder
    ));

    assert(ir_builder_build_function_entries(
        fixture.builder
    ));

    assert(ir_builder_build_function_bodies(
        fixture.builder
    ));

    IRFunction* ir_caller = test_find_ir_function(
        fixture.module,
        "call_test"
    );

    IRFunction* ir_callee = test_find_ir_function(
        fixture.module,
        callee->name
    );

    assert(ir_caller);
    assert(ir_callee);

    IRBasicBlock* entry = ir_caller->first_block;
    assert(entry);

    IRInstruction* instruction = entry->first_instruction;
    IRInstruction* first_call = NULL;
    IRInstruction* last_call = NULL;

    size_t call_count = 0;

    while (instruction) {
        if (instruction->opcode == IR_OP_CALL) {
            if (!first_call) {
                first_call = instruction;
            }

            last_call = instruction;
            call_count++;
        }

        instruction = instruction->next;
    }

    assert(first_call);
    assert(last_call);

    if (case_id == 4) {
        assert(call_count == 2);

        IRFunction* ir_inner = test_find_ir_function(
            fixture.module,
            "call_inner"
        );

        assert(ir_inner);
        assert(first_call->callee == ir_inner);
        assert(last_call->callee == ir_callee);
        assert(last_call->operands[0] == first_call->result);
    }

    else {
        assert(call_count == 1);
        assert(first_call->callee == ir_callee);
    }

    assert(last_call->operand_count == callee->parameter_count);
    assert(last_call->result);
    assert(last_call->result->type->kind == IR_TYPE_I32);

    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value == last_call->result);

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] CALL case %d\n", case_id);

    test_fixture_destroy(&fixture);
}

static void test_call_void_statement(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* void_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_VOID,
        0,
        false
    );

    SemanticFunction* callee = test_add_function(
        &fixture,
        "notify",
        void_type,
        false,
        NULL,
        NULL,
        0
    );

    SemanticFunction* caller = test_add_function(
        &fixture,
        "void_call_test",
        void_type,
        true,
        NULL,
        NULL,
        0
    );

    assert(callee && caller);

    AstExpr* call = test_call_expression(
        &fixture,
        callee,
        void_type,
        NULL,
        0
    );

    AstStmt* expression_statement = calloc(
        1,
        sizeof(AstStmt)
    );

    AstStmt* return_statement = calloc(
        1,
        sizeof(AstStmt)
    );

    assert(expression_statement && return_statement);

    expression_statement->kind = AST_STMT_EXPRESSION;
    expression_statement->expression_stmt.expression = call;

    return_statement->kind = AST_STMT_RETURN;

    test_append_statement(
        caller->declaration->body,
        expression_statement
    );

    test_append_statement(
        caller->declaration->body,
        return_statement
    );

    SemanticScope* root_scope = test_create_scope(
        &fixture,
        caller,
        caller->declaration->body,
        NULL
    );

    assert(root_scope);

    assert(ir_builder_build_function_signatures(
        fixture.builder
    ));

    assert(ir_builder_build_function_entries(
        fixture.builder
    ));

    assert(ir_builder_build_function_bodies(
        fixture.builder
    ));

    IRFunction* ir_caller = test_find_ir_function(
        fixture.module,
        "void_call_test"
    );

    IRFunction* ir_callee = test_find_ir_function(
        fixture.module,
        "notify"
    );

    assert(ir_caller && ir_callee);

    IRInstruction* instruction =
        ir_caller->first_block->first_instruction;

    assert(instruction);
    assert(instruction->opcode == IR_OP_CALL);
    assert(instruction->callee == ir_callee);
    assert(instruction->operand_count == 0);
    assert(instruction->result == NULL);
    assert(instruction->next == NULL);

    assert(ir_caller->first_block->terminator);
    assert(
        ir_caller->first_block->terminator->kind ==
        IR_TERM_RETURN
    );

    assert(ir_verify_module(fixture.module, stderr));

    printf("[PASS] CALL void statement\n");

    test_fixture_destroy(&fixture);
}

static void test_call_reject_argument_count(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticFunction* callee = test_add_function(
        &fixture,
        "expects_one",
        i32,
        false,
        (SemanticType*[]){i32},
        (const char*[]){"value"},
        1
    );

    SemanticFunction* caller = test_add_function(
        &fixture,
        "invalid_call_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(callee && caller);

    AstExpr* call = test_call_expression(
        &fixture,
        callee,
        i32,
        NULL,
        0
    );

    AstStmt* return_statement = calloc(
        1,
        sizeof(AstStmt)
    );

    assert(return_statement);

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = call;

    test_append_statement(
        caller->declaration->body,
        return_statement
    );

    SemanticScope* root_scope = test_create_scope(
        &fixture,
        caller,
        caller->declaration->body,
        NULL
    );

    assert(root_scope);

    assert(ir_builder_build_function_signatures(
        fixture.builder
    ));

    assert(ir_builder_build_function_entries(
        fixture.builder
    ));

    assert(!ir_builder_build_function_bodies(
        fixture.builder
    ));

    printf("[PASS] CALL rejects wrong argument count\n");

    test_fixture_destroy(&fixture);
}

static void test_struct_field_access(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* person_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_STRUCT,
        0,
        false
    );

    person_type->name = test_copy_string("Person");

    SemanticStruct* person = calloc(
        1,
        sizeof(SemanticStruct)
    );

    SemanticField* age_field = calloc(
        1,
        sizeof(SemanticField)
    );

    assert(person && age_field);

    person->name = person_type->name;
    person->type = person_type;
    person->field_count = 1;
    person->fields = age_field;

    age_field->name = test_copy_string("age");
    age_field->type = i32;
    age_field->index = 0;

    fixture.model->structures = person;

    SemanticFunction* function = test_add_function(
        &fixture,
        "struct_field_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    AstStmt* declaration = calloc(1, sizeof(AstStmt));
    AstStmt* expression_statement = calloc(1, sizeof(AstStmt));
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));

    AstExpr* assignment = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_target = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_object = calloc(1, sizeof(AstExpr));
    AstExpr* assigned_value = calloc(1, sizeof(AstExpr));

    AstExpr* return_member = calloc(1, sizeof(AstExpr));
    AstExpr* return_object = calloc(1, sizeof(AstExpr));

    assert(
        declaration &&
        expression_statement &&
        return_statement &&
        assignment &&
        assignment_target &&
        assignment_object &&
        assigned_value &&
        return_member &&
        return_object
    );

    /*
     * let person: Person;
     */
    declaration->kind = AST_STMT_LET;
    declaration->variable.name = test_copy_string("person");

    /*
     * person.age = 42;
     */
    assignment_object->kind = AST_EXPR_IDENTIFIER;
    assignment_object->identifier = test_copy_string("person");

    assignment_target->kind = AST_EXPR_MEMBER;
    assignment_target->member.object = assignment_object;
    assignment_target->member.member_name =
        test_copy_string("age");

    assigned_value->kind = AST_EXPR_INTEGER;
    assigned_value->integer_value = 42;

    assignment->kind = AST_EXPR_ASSIGN;
    assignment->binary.op = AST_OP_ASSIGN;
    assignment->binary.left = assignment_target;
    assignment->binary.right = assigned_value;

    expression_statement->kind = AST_STMT_EXPRESSION;
    expression_statement->expression_stmt.expression = assignment;

    /*
     * return person.age;
     */
    return_object->kind = AST_EXPR_IDENTIFIER;
    return_object->identifier = test_copy_string("person");

    return_member->kind = AST_EXPR_MEMBER;
    return_member->member.object = return_object;
    return_member->member.member_name =
        test_copy_string("age");

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = return_member;

    test_append_statement(body, declaration);
    test_append_statement(body, expression_statement);
    test_append_statement(body, return_statement);

    SemanticScope* scope = test_create_scope(
        &fixture,
        function,
        body,
        NULL
    );

    SemanticSymbol* symbol = test_add_local_symbol(
        scope,
        declaration,
        person_type,
        SEMANTIC_SYMBOL_VARIABLE,
        true
    );

    assert(symbol);

    /*
     * Register assignment object.
     */
    test_register_expression_info(
        &fixture,
        assignment_object,
        person_type,
        symbol
    );

    /*
     * Register assignment target.
     */
    test_register_expression_info(
        &fixture,
        assignment_target,
        i32,
        NULL
    );

    /*
     * Register assigned value.
     */
    test_register_expression_info(
        &fixture,
        assigned_value,
        i32,
        NULL
    );

    /*
     * Register return object.
     */
    test_register_expression_info(
        &fixture,
        return_object,
        person_type,
        symbol
    );

    /*
     * Register return member.
     */
    test_register_expression_info(
        &fixture,
        return_member,
        i32,
        NULL
    );

    /*
     * Set resolved field and lvalue metadata.
     */
    for (
        SemanticExpressionInfo* info = fixture.model->expressions;
        info;
        info = info->next
    ) {
        if (info->expression == assignment_target) {
            info->resolved_field = age_field;
            info->is_lvalue = true;
            info->is_mutable = true;
        }

        if (info->expression == return_member) {
            info->resolved_field = age_field;
            info->is_lvalue = true;
            info->is_mutable = true;
        }
    }

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "struct_field_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    bool found_gep = false;
    bool found_store = false;
    bool found_load = false;
    bool found_constant = false;

    for (
        IRInstruction* instruction = entry->first_instruction;
        instruction;
        instruction = instruction->next
    ) {
        if (instruction->opcode == IR_OP_GET_ELEMENT_PTR) {
            assert(instruction->field_index == 0);
            assert(instruction->operand_count == 1);

            assert(instruction->result);
            assert(instruction->result->type->kind == IR_TYPE_POINTER);
            assert(
                instruction->result->type->element_type->kind ==
                IR_TYPE_I32
            );

            found_gep = true;
        }

        if (instruction->opcode == IR_OP_CONSTANT) {
            assert(instruction->constant_value.signed_integer == 42);
            found_constant = true;
        }

        if (instruction->opcode == IR_OP_STORE) {
            assert(instruction->operand_count == 2);
            assert(instruction->operands[0]->type->kind == IR_TYPE_POINTER);

            found_store = true;
        }

        if (instruction->opcode == IR_OP_LOAD) {
            assert(instruction->operand_count == 1);
            assert(instruction->result->type->kind == IR_TYPE_I32);

            found_load = true;
        }
    }

    assert(found_gep);
    assert(found_constant);
    assert(found_store);
    assert(found_load);

    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value);

    assert(
        entry->terminator->return_value->type->kind == IR_TYPE_I32
    );

    assert(ir_verify_module(fixture.module, stderr));

    test_fixture_destroy(&fixture);
}

static void test_array_initialization_read_and_assignment(void) {
    IRBuilderTestFixture fixture;
    test_fixture_init(&fixture);

    SemanticType* i32 = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_INTEGER,
        32,
        true
    );

    SemanticType* array_type = test_add_type(
        fixture.model,
        SEMANTIC_TYPE_ARRAY,
        0,
        false
    );

    array_type->element_type = i32;
    array_type->array_size = 3;

    SemanticFunction* function = test_add_function(
        &fixture,
        "array_test",
        i32,
        true,
        NULL,
        NULL,
        0
    );

    assert(function);

    AstStmt* body = function->declaration->body;

    AstStmt* declaration = calloc(1, sizeof(AstStmt));
    AstStmt* assignment_statement = calloc(1, sizeof(AstStmt));
    AstStmt* return_statement = calloc(1, sizeof(AstStmt));

    AstExpr* initializer = calloc(1, sizeof(AstExpr));
    AstExpr* assignment = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_target = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_object = calloc(1, sizeof(AstExpr));
    AstExpr* assignment_index = calloc(1, sizeof(AstExpr));
    AstExpr* assigned_value = calloc(1, sizeof(AstExpr));

    AstExpr* return_index = calloc(1, sizeof(AstExpr));
    AstExpr* return_object = calloc(1, sizeof(AstExpr));
    AstExpr* return_element = calloc(1, sizeof(AstExpr));

    assert(
        declaration &&
        assignment_statement &&
        return_statement &&
        initializer &&
        assignment &&
        assignment_target &&
        assignment_object &&
        assignment_index &&
        assigned_value &&
        return_index &&
        return_object &&
        return_element
    );

    /*
     * let values = [10, 20, 30];
     */
    declaration->kind = AST_STMT_LET;
    declaration->variable.name = test_copy_string("values");

    initializer->kind = AST_EXPR_ARRAY;
    initializer->array.element_count = 3;
    initializer->array.elements = calloc(
        3,
        sizeof(AstExpr*)
    );

    assert(initializer->array.elements);

    for (size_t i = 0; i < 3; i++) {
        initializer->array.elements[i] = calloc(
            1,
            sizeof(AstExpr)
        );

        assert(initializer->array.elements[i]);

        initializer->array.elements[i]->kind = AST_EXPR_INTEGER;
        initializer->array.elements[i]->integer_value =
            (long long)(i + 1) * 10;
    }

    declaration->variable.initializer = initializer;

    /*
     * values[1] = 42;
     */
    assignment_object->kind = AST_EXPR_IDENTIFIER;
    assignment_object->identifier = test_copy_string("values");

    assignment_index->kind = AST_EXPR_INTEGER;
    assignment_index->integer_value = 1;

    assignment_target->kind = AST_EXPR_INDEX;
    assignment_target->index.object = assignment_object;
    assignment_target->index.index = assignment_index;

    assigned_value->kind = AST_EXPR_INTEGER;
    assigned_value->integer_value = 42;

    assignment->kind = AST_EXPR_ASSIGN;
    assignment->binary.op = AST_OP_ASSIGN;
    assignment->binary.left = assignment_target;
    assignment->binary.right = assigned_value;

    assignment_statement->kind = AST_STMT_EXPRESSION;
    assignment_statement->expression_stmt.expression = assignment;

    /*
     * return values[1];
     */
    return_object->kind = AST_EXPR_IDENTIFIER;
    return_object->identifier = test_copy_string("values");

    return_index->kind = AST_EXPR_INTEGER;
    return_index->integer_value = 1;

    return_element->kind = AST_EXPR_INDEX;
    return_element->index.object = return_object;
    return_element->index.index = return_index;

    return_statement->kind = AST_STMT_RETURN;
    return_statement->return_stmt.value = return_element;

    test_append_statement(body, declaration);
    test_append_statement(body, assignment_statement);
    test_append_statement(body, return_statement);

    /*
     * Create semantic scope and local symbol.
     */
    SemanticScope* scope = test_create_scope(
        &fixture,
        function,
        body,
        NULL
    );

    SemanticSymbol* symbol = test_add_local_symbol(
        scope,
        declaration,
        array_type,
        SEMANTIC_SYMBOL_VARIABLE,
        true
    );

    assert(symbol);

    /*
     * Register initializer element types.
     */
    for (size_t i = 0; i < 3; i++) {
        test_register_expression_info(
            &fixture,
            initializer->array.elements[i],
            i32,
            NULL
        );
    }

    /*
     * Register assignment expressions.
     */
    test_register_expression_info(
        &fixture,
        assignment_object,
        array_type,
        symbol
    );

    test_register_expression_info(
        &fixture,
        assignment_index,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        assignment_target,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        assigned_value,
        i32,
        NULL
    );

    /*
     * Register return expressions.
     */
    test_register_expression_info(
        &fixture,
        return_object,
        array_type,
        symbol
    );

    test_register_expression_info(
        &fixture,
        return_index,
        i32,
        NULL
    );

    test_register_expression_info(
        &fixture,
        return_element,
        i32,
        NULL
    );

    /*
     * Mark array element accesses as mutable lvalues.
     */
    for (
        SemanticExpressionInfo* info = fixture.model->expressions;
        info;
        info = info->next
    ) {
        if (info->expression == assignment_target ||
            info->expression == return_element) {
            info->is_lvalue = true;
            info->is_mutable = true;
        }
    }

    /*
     * Build IR.
     */
    assert(ir_builder_build_function_signatures(fixture.builder));
    assert(ir_builder_build_function_entries(fixture.builder));
    assert(ir_builder_build_function_bodies(fixture.builder));

    IRFunction* ir_function = test_find_ir_function(
        fixture.module,
        "array_test"
    );

    assert(ir_function);

    IRBasicBlock* entry = ir_function->first_block;
    assert(entry);

    /*
     * Validate generated array instructions.
     */
    size_t allocation_count = 0;
    size_t gep_count = 0;
    size_t store_count = 0;
    size_t load_count = 0;
    size_t constant_count = 0;

    bool found_initializer_values[3] = {
        false,
        false,
        false
    };

    bool found_assigned_value = false;

    IRInstruction* last_load = NULL;

    for (
        IRInstruction* instruction = entry->first_instruction;
        instruction;
        instruction = instruction->next
    ) {
        if (instruction->opcode == IR_OP_ALLOCA) {
            allocation_count++;

            assert(instruction->result);
            assert(instruction->result->type->kind == IR_TYPE_POINTER);
            assert(
                instruction->result->type->element_type->kind ==
                IR_TYPE_ARRAY
            );
            assert(
                instruction->result->type->element_type->array_size == 3
            );
        }

        if (instruction->opcode == IR_OP_CONSTANT) {
            constant_count++;

            assert(instruction->has_constant_value);
            assert(
                instruction->constant_kind ==
                IR_CONSTANT_SIGNED_INTEGER
            );

            long long value =
                instruction->constant_value.signed_integer;

            if (value == 10) found_initializer_values[0] = true;
            if (value == 20) found_initializer_values[1] = true;
            if (value == 30) found_initializer_values[2] = true;
            if (value == 42) found_assigned_value = true;
        }

        if (instruction->opcode == IR_OP_GET_ELEMENT_PTR) {
            gep_count++;

            assert(instruction->operand_count == 2);
            assert(instruction->operands[0]);
            assert(instruction->operands[1]);

            assert(instruction->result);
            assert(instruction->result->type->kind == IR_TYPE_POINTER);
            assert(
                instruction->result->type->element_type->kind ==
                IR_TYPE_I32
            );
        }

        if (instruction->opcode == IR_OP_STORE) {
            store_count++;

            assert(instruction->operand_count == 2);
            assert(instruction->operands[0]->type->kind == IR_TYPE_POINTER);
            assert(instruction->operands[1]->type->kind == IR_TYPE_I32);
        }

        if (instruction->opcode == IR_OP_LOAD) {
            load_count++;
            last_load = instruction;

            assert(instruction->operand_count == 1);
            assert(instruction->result);
            assert(instruction->result->type->kind == IR_TYPE_I32);
        }
    }

    /*
     * One allocation for the array.
     * Three GEPs for initialization.
     * One GEP for assignment.
     * One GEP for reading.
     */
    assert(allocation_count == 1);
    assert(gep_count == 5);

    /*
     * Three initializer stores plus one assignment store.
     */
    assert(store_count == 4);

    /*
     * One final element load.
     */
    assert(load_count == 1);
    assert(last_load);

    /*
     * Three initializer constants, two index constants,
     * and the assigned value.
     */
    assert(constant_count == 9);

    assert(found_initializer_values[0]);
    assert(found_initializer_values[1]);
    assert(found_initializer_values[2]);
    assert(found_assigned_value);

    /*
     * Return must use the loaded array element.
     */
    assert(entry->terminator);
    assert(entry->terminator->kind == IR_TERM_RETURN);
    assert(entry->terminator->return_value == last_load->result);

    /*
     * Verify the complete module.
     */
    assert(ir_verify_module(fixture.module, stderr));

    test_fixture_destroy(&fixture);
}

/* =====================================================
   Main
   ===================================================== */

int main(void) {
    printf("===== IR BUILDER TESTS =====\n\n");

    test_builder_lifecycle();
    printf("[PASS] Builder lifecycle\n");

    test_primitive_type_conversion();
    printf("[PASS] Primitive type conversion\n");

    test_aggregate_type_conversion();
    printf("[PASS] Pointer and array conversion\n");

    test_struct_and_enum_conversion();
    printf("[PASS] Struct and enum conversion\n");

    test_function_signatures();
    printf("[PASS] Function signatures\n");

    test_function_entry_blocks();
    printf("[PASS] Function entry blocks\n");

    test_function_body_construction();
    printf("[PASS] Function body construction\n");

    test_integer_return_construction();
    printf("[PASS] Integer return construction\n");

    test_integer_addition_construction();
    printf("[PASS] Integer addition construction\n");

    test_integer_arithmetic_operations();
    printf("[PASS] Integer arithmetic operations\n");

    test_integer_negation();
    printf("[PASS] Integer negation\n");

    test_nested_integer_expression();
    printf("[PASS] Nested integer expression\n");

    test_function_parameter_addition();
    printf("[PASS] Function parameter addition\n");

    test_function_parameter_return();
    printf("[PASS] Function parameter return\n");

    test_local_variable_load_return();
    printf("[PASS] Local variable load return\n");

    test_local_variable_assignment();
    printf("[PASS] Local variable load assigment\n");

    test_nested_scope_shadowing();
    printf("[PASS] Nested scope shadowing\n");

    test_comparison_and_logical_operations();
    printf("[PASS] Comparison and logical operations\n");

    test_struct_field_access();
    printf("[PASS] Struct field read and assignment\n");
     
    test_array_initialization_read_and_assignment();
    printf("[PASS] Array initialization, element read and assignment\n");

    printf("\n===== IF / ELSE TESTS =====\n");

    test_if_else_case(1);
    test_if_else_case(2);
    test_if_else_case(3);
    test_if_else_case(4);
    test_if_else_case(5);

    printf("\n===== WHILE TESTS =====\n");

    test_while_case(1);
    test_while_case(2);
    test_while_case(3);

    printf("\n===== FOR TESTS =====\n");

    test_for_case(1);
    test_for_case(2);
    test_for_case(3);

    printf("\n===== CALL TESTS =====\n");

    test_call_case(1);
    test_call_case(2);
    test_call_case(3);
    test_call_case(4);

    test_call_void_statement();
    test_call_reject_argument_count();  

    printf("\n============================\n");
    printf("All IR Builder tests passed.\n");
    printf("============================\n");

    return 0;
}
