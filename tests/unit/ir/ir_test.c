#include "ir.h"

#include <stdio.h>
#include <stdlib.h>

static size_t tests_passed = 0;
static size_t tests_failed = 0;

#define TEST(condition, name)                         \
    do {                                              \
        if (condition) {                              \
            tests_passed++;                           \
            printf("[PASS] %s\n", name);              \
        } else {                                      \
            tests_failed++;                           \
            printf("[FAIL] %s\n", name);              \
        }                                             \
    } while (0)

static IRInstruction* create_constant(
    IRFunction* function,
    IRBasicBlock* block,
    IRType* type
) {
    IRLocation location = {1, 1};

    IRInstruction* instruction = ir_instruction_new(
        function,
        IR_OP_CONSTANT,
        type,
        NULL,
        0,
        location
    );

    if (!instruction) {
        return NULL;
    }

    if (!ir_block_append_instruction(block, instruction)) {
        return NULL;
    }

    return instruction;
}


static void test_constant_values(void) {
    IRModule* module = ir_module_new("ConstantTests");

    TEST(module != NULL, "Constant test module creation");

    if (!module) {
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* u64 = ir_type_get_primitive(module, IR_TYPE_U64);
    IRType* f64 = ir_type_get_primitive(module, IR_TYPE_F64);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);
    IRType* char_type = ir_type_get_primitive(module, IR_TYPE_CHAR);

    IRFunction* function = ir_function_new(
        module,
        "constants",
        ir_type_get_primitive(module, IR_TYPE_VOID),
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    TEST(entry != NULL, "Constant test block creation");

    if (!entry || !i32 || !u64 || !f64 ||
        !bool_type || !char_type) {
        ir_module_free(module);
        return;
    }

    IRInstruction* signed_constant =
        create_constant(function, entry, i32);

    TEST(
        signed_constant &&
        ir_instruction_set_signed_constant(
            signed_constant,
            -42
        ),
        "Set signed integer constant"
    );

    TEST(
        signed_constant &&
        signed_constant->has_constant_value &&
        signed_constant->constant_kind ==
            IR_CONSTANT_SIGNED_INTEGER &&
        signed_constant->constant_value.signed_integer == -42,
        "Preserve signed integer constant value"
    );

    IRInstruction* unsigned_constant =
        create_constant(function, entry, u64);

    TEST(
        unsigned_constant &&
        ir_instruction_set_unsigned_constant(
            unsigned_constant,
            123456789ULL
        ),
        "Set unsigned integer constant"
    );

    TEST(
        unsigned_constant &&
        unsigned_constant->constant_value.unsigned_integer ==
            123456789ULL,
        "Preserve unsigned integer constant value"
    );

    IRInstruction* float_constant =
        create_constant(function, entry, f64);

    TEST(
        float_constant &&
        ir_instruction_set_float_constant(
            float_constant,
            3.141592653589793
        ),
        "Set floating-point constant"
    );

    TEST(
        float_constant &&
        float_constant->constant_value.floating_point ==
            3.141592653589793,
        "Preserve floating-point constant value"
    );

    IRInstruction* bool_constant =
        create_constant(function, entry, bool_type);

    TEST(
        bool_constant &&
        ir_instruction_set_bool_constant(
            bool_constant,
            true
        ),
        "Set boolean constant"
    );

    TEST(
        bool_constant &&
        bool_constant->constant_value.boolean,
        "Preserve boolean constant value"
    );

    IRInstruction* char_constant =
        create_constant(function, entry, char_type);

    TEST(
        char_constant &&
        ir_instruction_set_char_constant(
            char_constant,
            'A'
        ),
        "Set character constant"
    );

    TEST(
        char_constant &&
        char_constant->constant_value.character == 'A',
        "Preserve character constant value"
    );

    TEST(
        !ir_instruction_set_bool_constant(
            signed_constant,
            true
        ),
        "Reject constant value with mismatched type"
    );

    TEST(
        !ir_instruction_set_signed_constant(
            signed_constant,
            100
        ),
        "Reject duplicate constant assignment"
    );

    ir_module_free(module);
}

/* =====================================================
   Module and type tests
   ===================================================== */

static void test_module_and_types(void) {
    IRModule* module = ir_module_new("IRTests");

    TEST(module != NULL, "Module creation");

    if (!module) {
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);

    TEST(i32 != NULL, "Primitive i32 creation");
    TEST(bool_type != NULL, "Primitive bool creation");

    TEST(
        ir_type_get_primitive(module, IR_TYPE_I32) == i32,
        "Primitive type canonical identity"
    );

    IRType* pointer = ir_type_new_pointer(module, i32);

    TEST(
        pointer != NULL &&
        pointer->kind == IR_TYPE_POINTER &&
        pointer->element_type == i32,
        "Pointer type creation"
    );

    IRType* array = ir_type_new_array(module, i32, 5);

    TEST(
        array != NULL &&
        array->kind == IR_TYPE_ARRAY &&
        array->element_type == i32 &&
        array->array_size == 5,
        "Array type creation"
    );

    TEST(
        ir_type_new_array(module, i32, 0) == NULL,
        "Reject zero-sized array"
    );

    IRType* structure = ir_type_new_struct(module, "Point");

    TEST(structure != NULL, "Struct type creation");

    TEST(
        ir_type_add_field(structure, "x", i32),
        "Add first struct field"
    );

    TEST(
        ir_type_add_field(structure, "y", i32),
        "Add second struct field"
    );

    TEST(
        !ir_type_add_field(structure, "x", bool_type),
        "Reject duplicate struct field"
    );

    IRType* enumeration = ir_type_new_enum(module, "Color");

    TEST(enumeration != NULL, "Enum type creation");

    TEST(
        ir_type_add_variant(enumeration, "Red", NULL, 0),
        "Add enum variant without payload"
    );

    IRType* payload[] = {i32};

    TEST(
        ir_type_add_variant(enumeration, "Custom", payload, 1),
        "Add enum variant with payload"
    );

    TEST(
        !ir_type_add_variant(enumeration, "Red", NULL, 0),
        "Reject duplicate enum variant"
    );

    ir_module_free(module);
}

/* =====================================================
   Function and block tests
   ===================================================== */

static void test_functions_and_blocks(void) {
    IRModule* module = ir_module_new("FunctionTests");

    if (!module) {
        TEST(false, "Function test module creation");
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module,
        "calculate",
        i32,
        false
    );

    TEST(function != NULL, "Function creation");

    if (!function) {
        ir_module_free(module);
        return;
    }

    IRValue* first = ir_function_add_parameter(
        function,
        "first",
        i32
    );

    IRValue* second = ir_function_add_parameter(
        function,
        "second",
        i32
    );

    TEST(
        first != NULL &&
        first->kind == IR_VALUE_PARAMETER,
        "First function parameter"
    );

    TEST(
        second != NULL &&
        function->parameter_count == 2,
        "Second function parameter"
    );

    TEST(
        ir_function_add_parameter(function, "first", i32) == NULL,
        "Reject duplicate parameter name"
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    TEST(entry != NULL, "Basic block creation");

    TEST(
        ir_block_new(function, "entry") == NULL,
        "Reject duplicate basic block name"
    );

    IRInstruction* result = create_constant(
        function,
        entry,
        i32
    );

    TEST(result != NULL, "Instruction creation and insertion");

    TEST(
        ir_block_set_return(entry, result ? result->result : NULL),
        "Return terminator creation"
    );

    TEST(
        ir_verify_module(module, stderr),
        "Verify valid function"
    );

    IRFunction* external = ir_function_new(
        module,
        "external_function",
        bool_type,
        true
    );

    TEST(external != NULL, "External function creation");

    TEST(
        ir_verify_module(module, stderr),
        "Verify module containing external function"
    );

    ir_module_free(module);
}

/* =====================================================
   Control flow tests
   ===================================================== */

static void test_control_flow(void) {
    IRModule* module = ir_module_new("ControlFlowTests");

    if (!module) {
        TEST(false, "Control flow module creation");
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module,
        "choose",
        i32,
        false
    );

    IRValue* condition = ir_function_add_parameter(
        function,
        "condition",
        bool_type
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");

    TEST(
        function && condition && entry && left && right && merge,
        "Create control flow blocks and condition"
    );

    if (!entry || !left || !right || !merge || !condition) {
        ir_module_free(module);
        return;
    }

    TEST(
        ir_block_set_conditional_branch(
            entry,
            condition,
            left,
            right
        ),
        "Conditional branch creation"
    );

    IRInstruction* left_value = create_constant(
        function,
        left,
        i32
    );

    IRInstruction* right_value = create_constant(
        function,
        right,
        i32
    );

    TEST(
        left_value != NULL && right_value != NULL,
        "Create values in branch blocks"
    );

    TEST(
        ir_block_set_branch(left, merge),
        "Left branch terminator"
    );

    TEST(
        ir_block_set_branch(right, merge),
        "Right branch terminator"
    );

    IRLocation location = {1, 1};

    IRInstruction* phi = ir_instruction_new(
        function,
        IR_OP_PHI,
        i32,
        NULL,
        0,
        location
    );

    TEST(phi != NULL, "Phi instruction creation");

    if (phi) {
        TEST(
            ir_block_append_instruction(merge, phi),
            "Insert Phi instruction"
        );

        TEST(
            ir_phi_add_incoming(
                phi,
                left_value ? left_value->result : NULL,
                left
            ),
            "Add first Phi incoming value"
        );

        TEST(
            ir_phi_add_incoming(
                phi,
                right_value ? right_value->result : NULL,
                right
            ),
            "Add second Phi incoming value"
        );

        TEST(
            !ir_phi_add_incoming(
                phi,
                left_value ? left_value->result : NULL,
                left
            ),
            "Reject duplicate Phi incoming block"
        );
    }

    TEST(
        ir_block_set_return(
            merge,
            phi ? phi->result : NULL
        ),
        "Merge block return"
    );

    TEST(
        ir_verify_module(module, stderr),
        "Verify conditional control flow and Phi"
    );

    ir_module_free(module);
}

/* =====================================================
   Invalid IR tests
   ===================================================== */

static void test_invalid_ir(void) {
    IRModule* module = ir_module_new("InvalidTests");

    if (!module) {
        TEST(false, "Invalid IR module creation");
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module,
        "invalid_function",
        i32,
        false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    TEST(
        entry != NULL,
        "Create invalid test block"
    );

    TEST(
        !ir_verify_module(module, NULL),
        "Reject block without terminator"
    );

    ir_module_free(module);
}

/* =====================================================
   Main
   ===================================================== */

int main(void) {
    printf("========================================\n");
    printf("       MIXALL IR TEST SUITE\n");
    printf("========================================\n\n");

    test_module_and_types();
    test_constant_values();
    test_functions_and_blocks();
    test_control_flow();
    test_invalid_ir();

    printf("\n========================================\n");
    printf("SUMMARY\n");
    printf("========================================\n");
    printf("Passed: %zu\n", tests_passed);
    printf("Failed: %zu\n", tests_failed);
    printf("Total:  %zu\n", tests_passed + tests_failed);
    printf("========================================\n");

    return tests_failed == 0 ? 0 : 1;
}
