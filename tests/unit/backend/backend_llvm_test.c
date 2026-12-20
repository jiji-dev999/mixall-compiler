#include "backend_llvm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOCATION ((IRLocation){1, 1})

static IRInstruction* append_instruction(
    IRFunction* function,
    IRBasicBlock* block,
    IROpcode opcode,
    IRType* result_type,
    IRValue** operands,
    size_t operand_count
) {
    IRInstruction* instruction = ir_instruction_new(
        function,
        opcode,
        result_type,
        operands,
        operand_count,
        LOCATION
    );

    if (!instruction ||
        !ir_block_append_instruction(block, instruction)) {
        return NULL;
    }

    return instruction;
}

static IRInstruction* append_integer(
    IRFunction* function,
    IRBasicBlock* block,
    IRType* type,
    int64_t value
) {
    IRInstruction* instruction = append_instruction(
        function,
        block,
        IR_OP_CONSTANT,
        type,
        NULL,
        0
    );

    if (!instruction ||
        !ir_instruction_set_signed_constant(instruction, value)) {
        return NULL;
    }

    return instruction;
}

static IRModule* create_composite_module(void) {
    IRModule* module = ir_module_new(
        "mixall_llvm_composite_test"
    );

    if (!module) {
        return NULL;
    }

    IRType* void_type = ir_type_get_primitive(
        module, IR_TYPE_VOID
    );

    IRType* i32 = ir_type_get_primitive(
        module, IR_TYPE_I32
    );

    IRType* i64 = ir_type_get_primitive(
        module, IR_TYPE_I64
    );

    IRType* bool_type = ir_type_get_primitive(
        module, IR_TYPE_BOOL
    );

    if (!void_type || !i32 || !i64 || !bool_type) {
        goto fail;
    }

    /*
     * Aggregate types.
     */

    IRType* array_type = ir_type_new_array(
        module,
        i32,
        2
    );

    IRType* array_pointer = ir_type_new_pointer(
        module,
        array_type
    );

    IRType* i32_pointer = ir_type_new_pointer(
        module,
        i32
    );

    IRType* i64_pointer = ir_type_new_pointer(
        module,
        i64
    );

    IRType* structure_type = ir_type_new_struct(
        module,
        "CompositeData"
    );

    if (!array_type ||
        !array_pointer ||
        !i32_pointer ||
        !i64_pointer ||
        !structure_type) {
        goto fail;
    }

    if (!ir_type_add_field(structure_type, "value", i32) ||
        !ir_type_add_field(structure_type, "enabled", bool_type)) {
        goto fail;
    }

    IRType* structure_pointer = ir_type_new_pointer(
        module,
        structure_type
    );

    if (!structure_pointer) {
        goto fail;
    }

    /*
     * Function: add_values(i32, i32) -> i32
     */

    IRFunction* add_function = ir_function_new(
        module,
        "add_values",
        i32,
        false
    );

    if (!add_function) {
        goto fail;
    }

    IRValue* first = ir_function_add_parameter(
        add_function,
        "first",
        i32
    );

    IRValue* second = ir_function_add_parameter(
        add_function,
        "second",
        i32
    );

    IRBasicBlock* add_entry = ir_block_new(
        add_function,
        "entry"
    );

    if (!first || !second || !add_entry) {
        goto fail;
    }

    IRValue* add_operands[] = {
        first,
        second
    };

    IRInstruction* addition = append_instruction(
        add_function,
        add_entry,
        IR_OP_ADD,
        i32,
        add_operands,
        2
    );

    if (!addition ||
        !ir_block_set_return(add_entry, addition->result)) {
        goto fail;
    }

    /*
     * Function: main() -> i32
     */

    IRFunction* main_function = ir_function_new(
        module,
        "main",
        i32,
        false
    );

    if (!main_function) {
        goto fail;
    }

    IRBasicBlock* entry = ir_block_new(
        main_function,
        "entry"
    );

    IRBasicBlock* left = ir_block_new(
        main_function,
        "left"
    );

    IRBasicBlock* right = ir_block_new(
        main_function,
        "right"
    );

    IRBasicBlock* merge = ir_block_new(
        main_function,
        "merge"
    );

    if (!entry || !left || !right || !merge) {
        goto fail;
    }

    /*
     * 1. ALLOCA / STORE / LOAD
     */

    IRInstruction* scalar_alloca = append_instruction(
        main_function,
        entry,
        IR_OP_ALLOCA,
        i32_pointer,
        NULL,
        0
    );

    IRInstruction* scalar_constant = append_integer(
        main_function,
        entry,
        i32,
        7
    );

    if (!scalar_alloca || !scalar_constant) {
        goto fail;
    }

    IRValue* scalar_store_operands[] = {
        scalar_alloca->result,
        scalar_constant->result
    };

    if (!append_instruction(
            main_function,
            entry,
            IR_OP_STORE,
            NULL,
            scalar_store_operands,
            2)) {
        goto fail;
    }

    IRValue* scalar_load_operands[] = {
        scalar_alloca->result
    };

    IRInstruction* scalar_load = append_instruction(
        main_function,
        entry,
        IR_OP_LOAD,
        i32,
        scalar_load_operands,
        1
    );

    if (!scalar_load) {
        goto fail;
    }

    /*
     * 2. ARRAY GEP / STORE / LOAD
     */

    IRInstruction* array_alloca = append_instruction(
        main_function,
        entry,
        IR_OP_ALLOCA,
        array_pointer,
        NULL,
        0
    );

    IRInstruction* array_index = append_integer(
        main_function,
        entry,
        i32,
        1
    );

    if (!array_alloca || !array_index) {
        goto fail;
    }

    IRValue* array_gep_operands[] = {
        array_alloca->result,
        array_index->result
    };

    IRInstruction* array_gep = append_instruction(
        main_function,
        entry,
        IR_OP_GET_ELEMENT_PTR,
        i32_pointer,
        array_gep_operands,
        2
    );

    if (!array_gep) {
        goto fail;
    }

    IRInstruction* array_constant = append_integer(
        main_function,
        entry,
        i32,
        11
    );

    if (!array_constant) {
        goto fail;
    }

    IRValue* array_store_operands[] = {
        array_gep->result,
        array_constant->result
    };

    if (!append_instruction(
            main_function,
            entry,
            IR_OP_STORE,
            NULL,
            array_store_operands,
            2)) {
        goto fail;
    }

    IRValue* array_load_operands[] = {
        array_gep->result
    };

    IRInstruction* array_load = append_instruction(
        main_function,
        entry,
        IR_OP_LOAD,
        i32,
        array_load_operands,
        1
    );

    if (!array_load) {
        goto fail;
    }

    /*
     * 3. STRUCT GEP / STORE / LOAD
     */

    IRInstruction* structure_alloca = append_instruction(
        main_function,
        entry,
        IR_OP_ALLOCA,
        structure_pointer,
        NULL,
        0
    );

    if (!structure_alloca) {
        goto fail;
    }

    IRValue* structure_gep_operands[] = {
        structure_alloca->result
    };

    IRInstruction* structure_gep = append_instruction(
        main_function,
        entry,
        IR_OP_GET_ELEMENT_PTR,
        i32_pointer,
        structure_gep_operands,
        1
    );

    if (!structure_gep) {
        goto fail;
    }

    structure_gep->field_index = 0;

    IRValue* structure_store_operands[] = {
        structure_gep->result,
        scalar_load->result
    };

    if (!append_instruction(
            main_function,
            entry,
            IR_OP_STORE,
            NULL,
            structure_store_operands,
            2)) {
        goto fail;
    }

    IRValue* structure_load_operands[] = {
        structure_gep->result
    };

    IRInstruction* structure_load = append_instruction(
        main_function,
        entry,
        IR_OP_LOAD,
        i32,
        structure_load_operands,
        1
    );

    if (!structure_load) {
        goto fail;
    }

    /*
     * 4. CAST: i32 -> i64 -> i32
     */

    IRValue* cast_operands[] = {
        array_load->result
    };

    IRInstruction* cast_to_i64 = append_instruction(
        main_function,
        entry,
        IR_OP_CAST,
        i64,
        cast_operands,
        1
    );

    if (!cast_to_i64) {
        goto fail;
    }

    IRValue* cast_back_operands[] = {
        cast_to_i64->result
    };

    IRInstruction* cast_to_i32 = append_instruction(
        main_function,
        entry,
        IR_OP_CAST,
        i32,
        cast_back_operands,
        1
    );

    if (!cast_to_i32) {
        goto fail;
    }

    /*
     * 5. CALL add_values(scalar_load, array_load)
     */

    IRValue* call_operands[] = {
        scalar_load->result,
        array_load->result
    };

    IRInstruction* call = ir_instruction_new(
        main_function,
        IR_OP_CALL,
        i32,
        call_operands,
        2,
        LOCATION
    );

    if (!call ||
        !ir_instruction_set_callee(call, add_function) ||
        !ir_block_append_instruction(entry, call)) {
        goto fail;
    }

    /*
     * 6. CONDITIONAL BRANCH
     */

    IRInstruction* condition = ir_instruction_new(
        main_function,
        IR_OP_CONSTANT,
        bool_type,
        NULL,
        0,
        LOCATION
    );

    if (!condition ||
        !ir_instruction_set_bool_constant(condition, true) ||
        !ir_block_append_instruction(entry, condition)) {
        goto fail;
    }

    if (!ir_block_set_conditional_branch(
            entry,
            condition->result,
            left,
            right)) {
        goto fail;
    }

    /*
     * 7. Branch values and PHI
     */

    IRInstruction* left_value = append_integer(
        main_function,
        left,
        i32,
        100
    );

    IRInstruction* right_value = append_integer(
        main_function,
        right,
        i32,
        200
    );

    if (!left_value || !right_value) {
        goto fail;
    }

    if (!ir_block_set_branch(left, merge) ||
        !ir_block_set_branch(right, merge)) {
        goto fail;
    }

    IRInstruction* phi = ir_instruction_new(
        main_function,
        IR_OP_PHI,
        i32,
        NULL,
        0,
        LOCATION
    );

    if (!phi ||
        !ir_block_append_instruction(merge, phi)) {
        goto fail;
    }

    if (!ir_phi_add_incoming(
            phi,
            left_value->result,
            left) ||
        !ir_phi_add_incoming(
            phi,
            right_value->result,
            right)) {
        goto fail;
    }

    /*
     * 8. Combine results and return.
     */

    IRValue* sum_one_operands[] = {
        call->result,
        structure_load->result
    };

    IRInstruction* sum_one = append_instruction(
        main_function,
        merge,
        IR_OP_ADD,
        i32,
        sum_one_operands,
        2
    );

    if (!sum_one) {
        goto fail;
    }

    IRValue* sum_two_operands[] = {
        sum_one->result,
        cast_to_i32->result
    };

    IRInstruction* sum_two = append_instruction(
        main_function,
        merge,
        IR_OP_ADD,
        i32,
        sum_two_operands,
        2
    );

    if (!sum_two) {
        goto fail;
    }

    IRValue* sum_three_operands[] = {
        sum_two->result,
        phi->result
    };

    IRInstruction* sum_three = append_instruction(
        main_function,
        merge,
        IR_OP_ADD,
        i32,
        sum_three_operands,
        2
    );

    if (!sum_three ||
        !ir_block_set_return(merge, sum_three->result)) {
        goto fail;
    }

    return module;

fail:
    ir_module_free(module);
    return NULL;
}

int main(void) {
    const char* output_path =
        "/tmp/mixall_llvm_composite_test.o";

    printf("===== LLVM COMPOSITE BACKEND TESTS =====\n\n");

    IRModule* module = create_composite_module();

    if (!module) {
        fprintf(stderr, "[FAIL] Composite IR construction\n");
        return 1;
    }

    printf("[PASS] Composite IR construction\n");

    if (!ir_verify_module(module, stderr)) {
        fprintf(stderr, "[FAIL] Composite IR verification\n");
        ir_module_free(module);
        return 1;
    }

    printf("[PASS] Composite IR verification\n");

    Backend* backend = backend_llvm_new();

    if (!backend) {
        fprintf(stderr, "[FAIL] LLVM backend creation\n");
        ir_module_free(module);
        return 1;
    }

    BackendOptions options = {
        .output_path = output_path,
        .output_kind = BACKEND_OUTPUT_OBJECT,
        .optimization_level = 0,
        .target_triple = NULL,
        .cpu = NULL,
        .emit_debug_info = false
    };

    bool emitted = backend_emit_module(
        backend,
        module,
        &options,
        stderr
    );

    backend_free(backend);
    ir_module_free(module);

    if (!emitted) {
        fprintf(stderr, "[FAIL] Composite LLVM object generation\n");
        return 1;
    }

    printf("[PASS] Composite LLVM object generation\n");

    FILE* file = fopen(output_path, "rb");

    if (!file) {
        fprintf(stderr, "[FAIL] Open generated object\n");
        return 1;
    }

    unsigned char magic[4];

    size_t count = fread(magic, 1, sizeof(magic), file);

    fclose(file);

    if (count != 4 ||
        magic[0] != 0x7f ||
        magic[1] != 'E' ||
        magic[2] != 'L' ||
        magic[3] != 'F') {
        fprintf(stderr, "[FAIL] ELF object validation\n");
        remove(output_path);
        return 1;
    }

    printf("[PASS] ELF object validation\n");

    remove(output_path);

    printf("\nAll LLVM composite backend tests passed.\n");

    return 0;
}