#include "ir.h"

#include <stdio.h>
#include <stdlib.h>

static int passed = 0;
static int failed = 0;

static void check_result(
    const char* name,
    bool actual,
    bool expected
) {
    if (actual == expected) {
        passed++;
        printf("[PASS] %s\n", name);
    } else {
        failed++;
        printf("[FAIL] %s\n", name);
    }
}

static IRValue* add_value(
    IRFunction* function,
    IRBasicBlock* block,
    IRType* type
) {
    IRInstruction* instruction = ir_instruction_new(
        function,
        IR_OP_CONSTANT,
        type,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    if (!instruction ||
        !ir_block_append_instruction(block, instruction)) {
        return NULL;
    }

    return instruction->result;
}


static IRType* get_opcode_test_type(
    IRModule* module,
    IRTypeKind kind,
    IRType* i32
) {
    if (kind == IR_TYPE_POINTER) {
        return ir_type_new_pointer(module, i32);
    }

    return ir_type_get_primitive(module, kind);
}

static void verify_opcode_case(
    const char* name,
    IROpcode opcode,
    bool has_result,
    IRTypeKind result_kind,
    const IRTypeKind* operand_kinds,
    size_t operand_count,
    bool expected
) {
    IRModule* module = ir_module_new("opcode_test");

    if (!module) {
        check_result(name, false, expected);
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* void_type = ir_type_get_primitive(module, IR_TYPE_VOID);

    IRType* result_type = has_result
        ? get_opcode_test_type(module, result_kind, i32)
        : NULL;

    IRType* return_type = has_result
        ? result_type
        : void_type;

    IRFunction* function = ir_function_new(
        module,
        "test",
        return_type,
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    IRValue** operands = NULL;
    bool setup_ok = i32 && void_type && function && entry;

    if (operand_count > 0) {
        operands = calloc(operand_count, sizeof(IRValue*));

        if (!operands) {
            setup_ok = false;
        }
    }

    for (size_t i = 0; setup_ok && i < operand_count; i++) {
        IRType* operand_type = get_opcode_test_type(
            module,
            operand_kinds[i],
            i32
        );

        if (!operand_type) {
            setup_ok = false;
            break;
        }

        operands[i] = add_value(
            function,
            entry,
            operand_type
        );

        if (!operands[i]) {
            setup_ok = false;
        }
    }

    IRInstruction* instruction = NULL;

    if (setup_ok && (!has_result || result_type)) {
        instruction = ir_instruction_new(
            function,
            opcode,
            result_type,
            operands,
            operand_count,
            (IRLocation){0, 0}
        );

        if (!instruction ||
            !ir_block_append_instruction(entry, instruction)) {
            setup_ok = false;
        }
    } else {
        setup_ok = false;
    }

    if (setup_ok) {
        setup_ok = ir_block_set_return(
            entry,
            has_result ? instruction->result : NULL
        );
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(name, actual, expected);

    free(operands);
    ir_module_free(module);
}

/* Opcode arity and type tests */

static void test_opcode_validation(void) {
    IRTypeKind add_valid[] = {
        IR_TYPE_I32,
        IR_TYPE_I32
    };

    IRTypeKind add_wrong_arity[] = {
        IR_TYPE_I32
    };

    IRTypeKind add_wrong_types[] = {
        IR_TYPE_I32,
        IR_TYPE_BOOL
    };

    IRTypeKind float_operands[] = {
        IR_TYPE_F32,
        IR_TYPE_F32
    };

    IRTypeKind bool_operands[] = {
        IR_TYPE_BOOL,
        IR_TYPE_BOOL
    };

    IRTypeKind logical_wrong_types[] = {
        IR_TYPE_I32,
        IR_TYPE_BOOL
    };

    IRTypeKind pointer_operand[] = {
        IR_TYPE_POINTER
    };

    IRTypeKind store_valid[] = {
        IR_TYPE_POINTER,
        IR_TYPE_I32
    };

    IRTypeKind store_wrong_value[] = {
        IR_TYPE_POINTER,
        IR_TYPE_BOOL
    };

    IRTypeKind cast_operand[] = {
        IR_TYPE_I32
    };

    IRTypeKind negate_operand[] = {
        IR_TYPE_I32
    };

    verify_opcode_case(
        "Accept valid integer addition",
        IR_OP_ADD,
        true,
        IR_TYPE_I32,
        add_valid,
        2,
        true
    );

    verify_opcode_case(
        "Reject addition with wrong arity",
        IR_OP_ADD,
        true,
        IR_TYPE_I32,
        add_wrong_arity,
        1,
        false
    );

    verify_opcode_case(
        "Reject addition with mismatched types",
        IR_OP_ADD,
        true,
        IR_TYPE_I32,
        add_wrong_types,
        2,
        false
    );

    verify_opcode_case(
        "Accept modulo with floating point operands",
        IR_OP_MOD,
        true,
        IR_TYPE_F32,
        float_operands,
        2,
        true
    );

    verify_opcode_case(
        "Accept valid logical AND",
        IR_OP_LOGICAL_AND,
        true,
        IR_TYPE_BOOL,
        bool_operands,
        2,
        true
    );

    verify_opcode_case(
        "Reject logical AND with non-boolean operand",
        IR_OP_LOGICAL_AND,
        true,
        IR_TYPE_BOOL,
        logical_wrong_types,
        2,
        false
    );

    verify_opcode_case(
        "Accept valid alloca",
        IR_OP_ALLOCA,
        true,
        IR_TYPE_POINTER,
        NULL,
        0,
        true
    );

    verify_opcode_case(
        "Accept valid load",
        IR_OP_LOAD,
        true,
        IR_TYPE_I32,
        pointer_operand,
        1,
        true
    );

    verify_opcode_case(
        "Reject load from non-pointer",
        IR_OP_LOAD,
        true,
        IR_TYPE_I32,
        add_wrong_arity,
        1,
        false
    );

    verify_opcode_case(
        "Accept valid store",
        IR_OP_STORE,
        false,
        IR_TYPE_VOID,
        store_valid,
        2,
        true
    );

    verify_opcode_case(
        "Reject store with mismatched value type",
        IR_OP_STORE,
        false,
        IR_TYPE_VOID,
        store_wrong_value,
        2,
        false
    );

    verify_opcode_case(
        "Accept valid cast",
        IR_OP_CAST,
        true,
        IR_TYPE_F64,
        cast_operand,
        1,
        true
    );

    verify_opcode_case(
        "Accept valid negation",
        IR_OP_NEGATE,
        true,
        IR_TYPE_I32,
        negate_operand,
        1,
        true
    );
}

/* Return tests */

static void test_wrong_return_type(void) {
    IRModule* module = ir_module_new("wrong_return");

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRValue* value = add_value(function, entry, boolean);

    ir_block_set_return(entry, value);

    check_result(
        "Reject return with wrong type",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_void_return_value(void) {
    IRModule* module = ir_module_new("void_return_value");

    IRType* void_type = ir_type_get_primitive(module, IR_TYPE_VOID);
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module, "test", void_type, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRValue* value = add_value(function, entry, i32);

    ir_block_set_return(entry, value);

    check_result(
        "Reject value returned from void function",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_missing_return_value(void) {
    IRModule* module = ir_module_new("missing_return");

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    ir_block_set_return(entry, NULL);

    check_result(
        "Reject missing return value",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_valid_void_return(void) {
    IRModule* module = ir_module_new("valid_void");

    IRType* void_type = ir_type_get_primitive(module, IR_TYPE_VOID);

    IRFunction* function = ir_function_new(
        module, "test", void_type, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    ir_block_set_return(entry, NULL);

    check_result(
        "Accept valid void return",
        ir_verify_module(module, NULL),
        true
    );

    ir_module_free(module);
}

/* Phi tests */

static IRModule* create_phi_test(
    bool invalid_predecessor,
    bool missing_predecessor
) {
    IRModule* module = ir_module_new("phi_test");

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");
    IRBasicBlock* unrelated = NULL;

    if (invalid_predecessor) {
        unrelated = ir_block_new(function, "unrelated");
    }

    IRValue* condition = add_value(function, entry, boolean);

    IRValue* left_value = add_value(function, left, i32);
    IRValue* right_value = add_value(function, right, i32);

    IRValue* unrelated_value = NULL;

    if (invalid_predecessor) {
        unrelated_value = add_value(function, unrelated, i32);
    }

    ir_block_set_conditional_branch(
        entry, condition, left, right
    );

    ir_block_set_branch(left, merge);
    ir_block_set_branch(right, merge);

    if (invalid_predecessor) {
        ir_block_set_return(unrelated, unrelated_value);
    }

    IRInstruction* phi = ir_instruction_new(
        function,
        IR_OP_PHI,
        i32,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(merge, phi);

    ir_phi_add_incoming(phi, left_value, left);

    if (!missing_predecessor) {
        if (invalid_predecessor) {
            ir_phi_add_incoming(phi, unrelated_value, unrelated);
        } else {
            ir_phi_add_incoming(phi, right_value, right);
        }
    }

    ir_block_set_return(merge, phi->result);

    return module;
}

static void test_invalid_phi_predecessor(void) {
    IRModule* module = create_phi_test(true, false);

    check_result(
        "Reject Phi incoming from non-predecessor",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_missing_phi_predecessor(void) {
    IRModule* module = create_phi_test(false, true);

    check_result(
        "Reject Phi with missing predecessor",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_duplicate_ssa_id(void) {
    IRModule* module = ir_module_new("duplicate_ssa_id");

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    IRValue* first = add_value(function, entry, i32);
    IRValue* second = add_value(function, entry, i32);

    second->id = first->id;

    ir_block_set_return(entry, second);

    check_result(
        "Reject duplicate SSA IDs",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_ssa_id_out_of_range(void) {
    IRModule* module = ir_module_new("ssa_id_out_of_range");

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    IRValue* value = add_value(function, entry, i32);

    value->id = function->next_value_id;

    ir_block_set_return(entry, value);

    check_result(
        "Reject SSA ID outside allocated range",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}


static void test_use_before_definition(void) {
    IRModule* module = ir_module_new("use_before_definition");
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");

    IRInstruction* first = ir_instruction_new(
        function,
        IR_OP_ADD,
        i32,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(entry, first);

    IRValue* later = add_value(function, entry, i32);
    IRValue* later_second = add_value(function, entry, i32);

    first->operands = malloc(2 * sizeof(IRValue*));

    first->operands[0] = later;
    first->operands[1] = later_second;
    first->operand_count = 2;

    ir_block_set_return(entry, first->result);

    check_result(
        "Reject use before definition",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_non_dominating_definition(void) {
    IRModule* module = ir_module_new("non_dominating");
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRValue* condition = ir_function_add_parameter(
        function, "condition", boolean
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");

    IRValue* left_value = add_value(function, left, i32);

    ir_block_set_conditional_branch(
        entry, condition, left, right
    );

    ir_block_set_branch(left, merge);
    ir_block_set_branch(right, merge);

    IRValue* local_value = add_value(function, merge, i32);

    IRValue* operands[] = {
        left_value,
        local_value
    };

    IRInstruction* use = ir_instruction_new(
        function,
        IR_OP_ADD,
        i32,
        operands,
        2,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(merge, use);

    ir_block_set_return(merge, use->result);

    check_result(
        "Reject value from non-dominating block",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_valid_dominating_definition(void) {
    IRModule* module = ir_module_new("valid_dominance");
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRValue* condition = ir_function_add_parameter(
        function, "condition", boolean
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");

    IRValue* value = add_value(function, entry, i32);

    ir_block_set_conditional_branch(
        entry, condition, left, right
    );

    ir_block_set_branch(left, merge);
    ir_block_set_branch(right, merge);

    IRValue* local_value = add_value(function, merge, i32);

    IRValue* operands[] = {
        value,
        local_value
    };

    IRInstruction* use = ir_instruction_new(
        function,
        IR_OP_ADD,
        i32,
        operands,
        2,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(merge, use);

    ir_block_set_return(merge, use->result);

    check_result(
        "Accept value from dominating block",
        ir_verify_module(module, stderr),
        true
    );

    ir_module_free(module);
}

static void test_valid_phi_edge_dominance(void) {
    IRModule* module = ir_module_new("valid_phi_dominance");
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRValue* condition = ir_function_add_parameter(
        function, "condition", boolean
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");

    IRValue* left_value = add_value(function, left, i32);
    IRValue* right_value = add_value(function, right, i32);

    ir_block_set_conditional_branch(
        entry, condition, left, right
    );

    ir_block_set_branch(left, merge);
    ir_block_set_branch(right, merge);

    IRInstruction* phi = ir_instruction_new(
        function,
        IR_OP_PHI,
        i32,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(merge, phi);

    ir_phi_add_incoming(phi, left_value, left);
    ir_phi_add_incoming(phi, right_value, right);

    ir_block_set_return(merge, phi->result);

    check_result(
        "Accept valid Phi incoming edge values",
        ir_verify_module(module, stderr),
        true
    );

    ir_module_free(module);
}

static void test_invalid_phi_edge_dominance(void) {
    IRModule* module = ir_module_new("invalid_phi_dominance");
    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* boolean = ir_type_get_primitive(module, IR_TYPE_BOOL);

    IRFunction* function = ir_function_new(
        module, "test", i32, false
    );

    IRValue* condition = ir_function_add_parameter(
        function, "condition", boolean
    );

    IRBasicBlock* entry = ir_block_new(function, "entry");
    IRBasicBlock* left = ir_block_new(function, "left");
    IRBasicBlock* right = ir_block_new(function, "right");
    IRBasicBlock* merge = ir_block_new(function, "merge");

    IRValue* left_value = add_value(function, left, i32);
    IRValue* right_value = add_value(function, right, i32);

    ir_block_set_conditional_branch(
        entry, condition, left, right
    );

    ir_block_set_branch(left, merge);
    ir_block_set_branch(right, merge);

    IRInstruction* phi = ir_instruction_new(
        function,
        IR_OP_PHI,
        i32,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    ir_block_append_instruction(merge, phi);

    /*
     * The value defined in left cannot be used
     * on the incoming edge from right.
     */

    ir_phi_add_incoming(phi, left_value, left);
    ir_phi_add_incoming(phi, left_value, right);

    (void)right_value;

    ir_block_set_return(merge, phi->result);

    check_result(
        "Reject invalid Phi incoming edge dominance",
        ir_verify_module(module, NULL),
        false
    );

    ir_module_free(module);
}

static void test_call_target_assignment(void) {
    IRModule* module = ir_module_new("CallTargetTests");

    if (!module) {
        check_result(
            "Create CALL target module",
            false,
            true
        );
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* callee = ir_function_new(
        module,
        "calculate",
        i32,
        true
    );

    IRFunction* caller = ir_function_new(
        module,
        "main",
        i32,
        false
    );

    IRBasicBlock* entry = ir_block_new(caller, "entry");

    IRInstruction* call = ir_instruction_new(
        caller,
        IR_OP_CALL,
        i32,
        NULL,
        0,
        (IRLocation){0, 0}
    );

    bool created = i32 &&
        callee &&
        caller &&
        entry &&
        call;

    check_result(
        "Create CALL instruction",
        created,
        true
    );

    if (created) {
        check_result(
            "Assign CALL target",
            ir_instruction_set_callee(call, callee),
            true
        );

        check_result(
            "Reject assigning CALL target twice",
            ir_instruction_set_callee(call, callee),
            false
        );

        check_result(
            "Reject CALL target assignment to non-CALL",
            ir_instruction_set_callee(
                ir_instruction_new(
                    caller,
                    IR_OP_ADD,
                    i32,
                    NULL,
                    0,
                    (IRLocation){0, 0}
                ),
                callee
            ),
            false
        );
    }

    ir_module_free(module);
}

typedef enum {
    CALL_CASE_VALID_NON_VOID,
    CALL_CASE_VALID_VOID,
    CALL_CASE_MISSING_CALLEE,
    CALL_CASE_FOREIGN_CALLEE,
    CALL_CASE_WRONG_ARGUMENT_COUNT,
    CALL_CASE_WRONG_ARGUMENT_TYPE,
    CALL_CASE_VOID_WITH_RESULT,
    CALL_CASE_NON_VOID_WITHOUT_RESULT,
    CALL_CASE_WRONG_RETURN_TYPE
} CallVerificationCase;

static void verify_call_case(
    const char* name,
    CallVerificationCase test_case,
    bool expected
) {
    IRModule* module = ir_module_new("CallVerificationTests");
    IRModule* foreign_module = NULL;

    if (!module) {
        check_result(name, false, expected);
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);
    IRType* void_type = ir_type_get_primitive(module, IR_TYPE_VOID);

    bool callee_returns_void =
        test_case == CALL_CASE_VALID_VOID ||
        test_case == CALL_CASE_VOID_WITH_RESULT;

    IRType* callee_return_type = callee_returns_void
        ? void_type
        : i32;

    IRFunction* callee = NULL;

    if (test_case == CALL_CASE_FOREIGN_CALLEE) {
        foreign_module = ir_module_new("ForeignModule");

        if (foreign_module) {
            IRType* foreign_i32 = ir_type_get_primitive(
                foreign_module,
                IR_TYPE_I32
            );

            callee = ir_function_new(
                foreign_module,
                "foreign_function",
                foreign_i32,
                true
            );
        }
    } else {
        callee = ir_function_new(
            module,
            "callee",
            callee_return_type,
            true
        );
    }

    if (!callee) {
        check_result(name, false, expected);
        ir_module_free(module);
        ir_module_free(foreign_module);
        return;
    }

    bool callee_has_parameter =
        test_case == CALL_CASE_VALID_NON_VOID ||
        test_case == CALL_CASE_WRONG_ARGUMENT_COUNT ||
        test_case == CALL_CASE_WRONG_ARGUMENT_TYPE;

    IRType* callee_parameter_type = i32;

    if (callee_has_parameter) {
        if (!ir_function_add_parameter(
            callee,
            "value",
            callee_parameter_type
        )) {
            check_result(name, false, expected);
            ir_module_free(module);
            ir_module_free(foreign_module);
            return;
        }
    }

    bool caller_returns_void =
        test_case == CALL_CASE_VALID_VOID;

    IRFunction* caller = ir_function_new(
        module,
        "caller",
        caller_returns_void ? void_type : i32,
        false
    );

    IRType* caller_parameter_type =
        test_case == CALL_CASE_WRONG_ARGUMENT_TYPE
            ? bool_type
            : i32;

    IRValue* argument = NULL;

    if (test_case != CALL_CASE_WRONG_ARGUMENT_COUNT &&
        test_case != CALL_CASE_FOREIGN_CALLEE) {
        argument = ir_function_add_parameter(
            caller,
            "argument",
            caller_parameter_type
        );
    }

    IRBasicBlock* entry = caller
        ? ir_block_new(caller, "entry")
        : NULL;

    size_t operand_count =
        test_case == CALL_CASE_VALID_NON_VOID ||
        test_case == CALL_CASE_WRONG_ARGUMENT_TYPE
            ? 1
            : 0;

    IRValue* operands[1] = {argument};

    bool call_has_result =
        test_case != CALL_CASE_VALID_VOID &&
        test_case != CALL_CASE_NON_VOID_WITHOUT_RESULT;

    IRType* call_result_type = call_has_result
        ? (
            test_case == CALL_CASE_WRONG_RETURN_TYPE
                ? bool_type
                : i32
        )
        : NULL;

    IRInstruction* call = NULL;

    if (caller && entry) {
        call = ir_instruction_new(
            caller,
            IR_OP_CALL,
            call_result_type,
            operand_count > 0 ? operands : NULL,
            operand_count,
            (IRLocation){0, 0}
        );
    }

    bool setup_ok =
        i32 &&
        bool_type &&
        void_type &&
        callee &&
        caller &&
        entry &&
        call &&
        (operand_count == 0 || argument);

    if (setup_ok &&
        test_case != CALL_CASE_MISSING_CALLEE) {
        setup_ok = ir_instruction_set_callee(call, callee);
    }

    if (setup_ok) {
        setup_ok = ir_block_append_instruction(entry, call);
    }

    if (setup_ok) {
        IRValue* return_value = NULL;

        if (!caller_returns_void) {
            if (call->result &&
                call->result->type == i32) {
                return_value = call->result;
            } else {
                IRInstruction* fallback = ir_instruction_new(
                    caller,
                    IR_OP_CONSTANT,
                    i32,
                    NULL,
                    0,
                    (IRLocation){0, 0}
                );

                if (fallback &&
                    ir_block_append_instruction(entry, fallback)) {
                    return_value = fallback->result;
                } else {
                    setup_ok = false;
                }
            }
        }

        if (setup_ok) {
            setup_ok = ir_block_set_return(entry, return_value);
        }
    }
/*
    fprintf(
        stderr,
        "\n[CALL DEBUG] Case: %s | setup_ok: %s\n",
        name,
        setup_ok ? "true" : "false"
    );
*/
    bool actual = setup_ok && ir_verify_module(module, NULL);

    check_result(name, actual, expected);

    ir_module_free(module);
    ir_module_free(foreign_module);
}

static void test_call_verification(void) {
    verify_call_case(
        "Accept valid non-void CALL",
        CALL_CASE_VALID_NON_VOID,
        true
    );

    verify_call_case(
        "Accept valid void CALL",
        CALL_CASE_VALID_VOID,
        true
    );

    verify_call_case(
        "Reject CALL without callee",
        CALL_CASE_MISSING_CALLEE,
        false
    );

    verify_call_case(
        "Reject CALL to foreign module function",
        CALL_CASE_FOREIGN_CALLEE,
        false
    );

    verify_call_case(
        "Reject CALL with wrong argument count",
        CALL_CASE_WRONG_ARGUMENT_COUNT,
        false
    );

    verify_call_case(
        "Reject CALL with wrong argument type",
        CALL_CASE_WRONG_ARGUMENT_TYPE,
        false
    );

    verify_call_case(
        "Reject void CALL with result",
        CALL_CASE_VOID_WITH_RESULT,
        false
    );

    verify_call_case(
        "Reject non-void CALL without result",
        CALL_CASE_NON_VOID_WITHOUT_RESULT,
        false
    );

    verify_call_case(
        "Reject CALL with wrong return type",
        CALL_CASE_WRONG_RETURN_TYPE,
        false
    );
}

typedef enum {
    GEP_CASE_VALID_ARRAY,
    GEP_CASE_WRONG_ARRAY_INDEX_TYPE,
    GEP_CASE_WRONG_ARRAY_RESULT_TYPE,
    GEP_CASE_VALID_STRUCT,
    GEP_CASE_STRUCT_FIELD_OUT_OF_RANGE,
    GEP_CASE_WRONG_STRUCT_RESULT_TYPE
} GEPTestCase;


static void verify_gep_case(
    const char* name,
    GEPTestCase test_case,
    bool expected
) {
    IRModule* module = ir_module_new("gep_test");

    if (!module) {
        check_result(name, false, expected);
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);
    IRType* bool_type = ir_type_get_primitive(module, IR_TYPE_BOOL);

    bool is_array =
        test_case == GEP_CASE_VALID_ARRAY ||
        test_case == GEP_CASE_WRONG_ARRAY_INDEX_TYPE ||
        test_case == GEP_CASE_WRONG_ARRAY_RESULT_TYPE;

    IRType* aggregate_type = NULL;
    IRType* element_type = NULL;

    if (is_array) {
        element_type =
            test_case == GEP_CASE_WRONG_ARRAY_RESULT_TYPE
                ? bool_type
                : i32;

        aggregate_type = ir_type_new_array(
            module,
            i32,
            10
        );
    } else {
        aggregate_type = ir_type_new_struct(
            module,
            "Person"
        );

        if (aggregate_type) {
            ir_type_add_field(
                aggregate_type,
                "age",
                i32
            );

            ir_type_add_field(
                aggregate_type,
                "active",
                bool_type
            );
        }

        element_type =
            test_case == GEP_CASE_WRONG_STRUCT_RESULT_TYPE
                ? bool_type
                : i32;
    }

    IRType* pointer_type = aggregate_type
        ? ir_type_new_pointer(module, aggregate_type)
        : NULL;

    IRType* result_type = element_type
        ? ir_type_new_pointer(module, element_type)
        : NULL;

    IRFunction* function = ir_function_new(
        module,
        "test_gep",
        result_type,
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    bool setup_ok =
        i32 &&
        bool_type &&
        aggregate_type &&
        pointer_type &&
        result_type &&
        function &&
        entry;

    IRInstruction* allocation = NULL;

    if (setup_ok) {
        allocation = ir_instruction_new(
            function,
            IR_OP_ALLOCA,
            pointer_type,
            NULL,
            0,
            (IRLocation){0, 0}
        );

        if (!allocation ||
            !ir_block_append_instruction(entry, allocation)) {
            setup_ok = false;
        }
    }

    IRValue* operands[2] = {NULL, NULL};
    size_t operand_count = is_array ? 2 : 1;

    if (setup_ok) {
        operands[0] = allocation->result;

        if (is_array) {
            IRType* index_type =
                test_case == GEP_CASE_WRONG_ARRAY_INDEX_TYPE
                    ? bool_type
                    : i32;

            operands[1] = add_value(
                function,
                entry,
                index_type
            );

            if (!operands[1]) {
                setup_ok = false;
            }
        }
    }

    IRInstruction* gep = NULL;

    if (setup_ok) {
        gep = ir_instruction_new(
            function,
            IR_OP_GET_ELEMENT_PTR,
            result_type,
            operands,
            operand_count,
            (IRLocation){0, 0}
        );

        if (!gep) {
            setup_ok = false;
        }
    }

    if (setup_ok && !is_array) {
        gep->field_index =
            test_case == GEP_CASE_STRUCT_FIELD_OUT_OF_RANGE
                ? 2
                : 0;
    }

    if (setup_ok &&
        !ir_block_append_instruction(entry, gep)) {
        setup_ok = false;
    }

    if (setup_ok) {
        setup_ok = ir_block_set_return(
            entry,
            gep->result
        );
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(name, actual, expected);

    ir_module_free(module);
}


static void test_get_element_ptr(void) {
    verify_gep_case(
        "Accept valid array element access",
        GEP_CASE_VALID_ARRAY,
        true
    );

    verify_gep_case(
        "Reject array access with non-integer index",
        GEP_CASE_WRONG_ARRAY_INDEX_TYPE,
        false
    );

    verify_gep_case(
        "Reject array access with wrong result type",
        GEP_CASE_WRONG_ARRAY_RESULT_TYPE,
        false
    );

    verify_gep_case(
        "Accept valid struct field access",
        GEP_CASE_VALID_STRUCT,
        true
    );

    verify_gep_case(
        "Reject struct field index out of range",
        GEP_CASE_STRUCT_FIELD_OUT_OF_RANGE,
        false
    );

    verify_gep_case(
        "Reject struct access with wrong field type",
        GEP_CASE_WRONG_STRUCT_RESULT_TYPE,
        false
    );
}

typedef enum {
    MEMORY_CASE_ALLOCA_NULL_ELEMENT,
    MEMORY_CASE_LOAD_NULL_ELEMENT,
    MEMORY_CASE_STORE_NULL_ELEMENT
} MemoryPointerTestCase;


static void verify_memory_pointer_case(
    const char* name,
    MemoryPointerTestCase test_case
) {
    IRModule* module = ir_module_new("memory_pointer_test");

    if (!module) {
        check_result(name, false, false);
        return;
    }

    IRType* i32 = ir_type_get_primitive(
        module,
        IR_TYPE_I32
    );

    IRType* void_type = ir_type_get_primitive(
        module,
        IR_TYPE_VOID
    );

    IRType* pointer_type = ir_type_new_pointer(
        module,
        i32
    );

    if (pointer_type) {
        /*
         * Simulate an invalid pointer type
         * with no element type.
         */
        pointer_type->element_type = NULL;
    }

    IRType* return_type =
        test_case == MEMORY_CASE_ALLOCA_NULL_ELEMENT
            ? pointer_type
            : test_case == MEMORY_CASE_LOAD_NULL_ELEMENT
                ? i32
                : void_type;

    IRFunction* function = ir_function_new(
        module,
        "test_memory",
        return_type,
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    bool setup_ok =
        i32 &&
        void_type &&
        pointer_type &&
        function &&
        entry;

    if (setup_ok &&
        test_case == MEMORY_CASE_ALLOCA_NULL_ELEMENT) {

        IRInstruction* allocation = ir_instruction_new(
            function,
            IR_OP_ALLOCA,
            pointer_type,
            NULL,
            0,
            (IRLocation){0, 0}
        );

        if (!allocation ||
            !ir_block_append_instruction(entry, allocation)) {
            setup_ok = false;
        }

        if (setup_ok) {
            setup_ok = ir_block_set_return(
                entry,
                allocation->result
            );
        }
    }

    if (setup_ok &&
        test_case == MEMORY_CASE_LOAD_NULL_ELEMENT) {

        IRValue* pointer = add_value(
            function,
            entry,
            pointer_type
        );

        if (!pointer) {
            setup_ok = false;
        }

        IRValue* operands[] = {
            pointer
        };

        IRInstruction* load = setup_ok
            ? ir_instruction_new(
                function,
                IR_OP_LOAD,
                i32,
                operands,
                1,
                (IRLocation){0, 0}
            )
            : NULL;

        if (!load ||
            !ir_block_append_instruction(entry, load)) {
            setup_ok = false;
        }

        if (setup_ok) {
            setup_ok = ir_block_set_return(
                entry,
                load->result
            );
        }
    }

    if (setup_ok &&
        test_case == MEMORY_CASE_STORE_NULL_ELEMENT) {

        IRValue* pointer = add_value(
            function,
            entry,
            pointer_type
        );

        IRValue* value = add_value(
            function,
            entry,
            i32
        );

        IRValue* operands[] = {
            pointer,
            value
        };

        IRInstruction* store =
            pointer && value
                ? ir_instruction_new(
                    function,
                    IR_OP_STORE,
                    NULL,
                    operands,
                    2,
                    (IRLocation){0, 0}
                )
                : NULL;

        if (!store ||
            !ir_block_append_instruction(entry, store)) {
            setup_ok = false;
        }

        if (setup_ok) {
            setup_ok = ir_block_set_return(
                entry,
                NULL
            );
        }
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(name, actual, false);

    ir_module_free(module);
}


static void test_memory_pointer_validation(void) {
    verify_memory_pointer_case(
        "Reject ALLOCA with null pointer element type",
        MEMORY_CASE_ALLOCA_NULL_ELEMENT
    );

    verify_memory_pointer_case(
        "Reject LOAD from pointer with null element type",
        MEMORY_CASE_LOAD_NULL_ELEMENT
    );

    verify_memory_pointer_case(
        "Reject STORE through pointer with null element type",
        MEMORY_CASE_STORE_NULL_ELEMENT
    );
}

typedef enum {
    CAST_CASE_VALID_INTEGER_TO_INTEGER,
    CAST_CASE_VALID_INTEGER_TO_FLOAT,
    CAST_CASE_VALID_FLOAT_TO_INTEGER,
    CAST_CASE_VALID_FLOAT_TO_FLOAT,
    CAST_CASE_VALID_CHAR_TO_INTEGER,
    CAST_CASE_VALID_INTEGER_TO_CHAR,
    CAST_CASE_INVALID_BOOL_TO_INTEGER,
    CAST_CASE_INVALID_POINTER_TO_POINTER,
    CAST_CASE_INVALID_INTEGER_TO_VOID,
    CAST_CASE_INVALID_STRUCT_TO_INTEGER
} CastTestCase;


static void verify_cast_case(
    const char* name,
    CastTestCase test_case,
    bool expected
) {
    IRModule* module = ir_module_new("cast_test");

    if (!module) {
        check_result(name, false, expected);
        return;
    }

    IRType* i32 = ir_type_get_primitive(
        module,
        IR_TYPE_I32
    );

    IRType* f32 = ir_type_get_primitive(
        module,
        IR_TYPE_F32
    );

    IRType* char_type = ir_type_get_primitive(
        module,
        IR_TYPE_CHAR
    );

    IRType* bool_type = ir_type_get_primitive(
        module,
        IR_TYPE_BOOL
    );

    IRType* void_type = ir_type_get_primitive(
        module,
        IR_TYPE_VOID
    );

    IRType* pointer_type = ir_type_new_pointer(
        module,
        i32
    );

    IRType* struct_type = ir_type_new_struct(
        module,
        "CastTestStruct"
    );

    IRType* source_type = NULL;
    IRType* target_type = NULL;

    switch (test_case) {
        case CAST_CASE_VALID_INTEGER_TO_INTEGER:
            source_type = i32;
            target_type = i32;
            break;

        case CAST_CASE_VALID_INTEGER_TO_FLOAT:
            source_type = i32;
            target_type = f32;
            break;

        case CAST_CASE_VALID_FLOAT_TO_INTEGER:
            source_type = f32;
            target_type = i32;
            break;

        case CAST_CASE_VALID_FLOAT_TO_FLOAT:
            source_type = f32;
            target_type = f32;
            break;

        case CAST_CASE_VALID_CHAR_TO_INTEGER:
            source_type = char_type;
            target_type = i32;
            break;

        case CAST_CASE_VALID_INTEGER_TO_CHAR:
            source_type = i32;
            target_type = char_type;
            break;

        case CAST_CASE_INVALID_BOOL_TO_INTEGER:
            source_type = bool_type;
            target_type = i32;
            break;

        case CAST_CASE_INVALID_POINTER_TO_POINTER:
            source_type = pointer_type;
            target_type = pointer_type;
            break;

        case CAST_CASE_INVALID_INTEGER_TO_VOID:
            source_type = i32;
            target_type = void_type;
            break;

        case CAST_CASE_INVALID_STRUCT_TO_INTEGER:
            source_type = struct_type;
            target_type = i32;
            break;
    }

    bool setup_ok =
        i32 &&
        f32 &&
        char_type &&
        bool_type &&
        void_type &&
        pointer_type &&
        struct_type &&
        source_type &&
        target_type;

    IRFunction* function = setup_ok
        ? ir_function_new(
            module,
            "test_cast",
            target_type,
            false
        )
        : NULL;

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    setup_ok = setup_ok && function && entry;

    IRValue* source = setup_ok
        ? add_value(
            function,
            entry,
            source_type
        )
        : NULL;

    setup_ok = setup_ok && source;

    IRValue* operands[] = {
        source
    };

    IRInstruction* cast = setup_ok
        ? ir_instruction_new(
            function,
            IR_OP_CAST,
            target_type,
            operands,
            1,
            (IRLocation){0, 0}
        )
        : NULL;

    if (!cast ||
        !ir_block_append_instruction(entry, cast)) {
        setup_ok = false;
    }

    if (setup_ok) {
        setup_ok = ir_block_set_return(
            entry,
            target_type->kind == IR_TYPE_VOID
                ? NULL
                : cast->result
        );
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(name, actual, expected);

    ir_module_free(module);
}


static void test_cast_validation(void) {
    verify_cast_case(
        "Accept INTEGER to INTEGER CAST",
        CAST_CASE_VALID_INTEGER_TO_INTEGER,
        true
    );

    verify_cast_case(
        "Accept INTEGER to FLOAT CAST",
        CAST_CASE_VALID_INTEGER_TO_FLOAT,
        true
    );

    verify_cast_case(
        "Accept FLOAT to INTEGER CAST",
        CAST_CASE_VALID_FLOAT_TO_INTEGER,
        true
    );

    verify_cast_case(
        "Accept FLOAT to FLOAT CAST",
        CAST_CASE_VALID_FLOAT_TO_FLOAT,
        true
    );

    verify_cast_case(
        "Accept CHAR to INTEGER CAST",
        CAST_CASE_VALID_CHAR_TO_INTEGER,
        true
    );

    verify_cast_case(
        "Accept INTEGER to CHAR CAST",
        CAST_CASE_VALID_INTEGER_TO_CHAR,
        true
    );

    verify_cast_case(
        "Reject BOOL to INTEGER CAST",
        CAST_CASE_INVALID_BOOL_TO_INTEGER,
        false
    );

    verify_cast_case(
        "Accept POINTER to POINTER CAST",
        CAST_CASE_INVALID_POINTER_TO_POINTER,
        true
    );

    verify_cast_case(
        "Reject INTEGER to VOID CAST",
        CAST_CASE_INVALID_INTEGER_TO_VOID,
        false
    );

    verify_cast_case(
        "Reject STRUCT to INTEGER CAST",
        CAST_CASE_INVALID_STRUCT_TO_INTEGER,
        false
    );
}

static void test_phi_type_validation(void) {
    IRModule* module = ir_module_new("phi_type_test");

    if (!module) {
        check_result(
            "Reject PHI with mismatched incoming type",
            false,
            false
        );
        return;
    }

    IRType* i32 = ir_type_get_primitive(
        module,
        IR_TYPE_I32
    );

    IRType* bool_type = ir_type_get_primitive(
        module,
        IR_TYPE_BOOL
    );

    IRFunction* function = ir_function_new(
        module,
        "test_phi_type",
        i32,
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    IRBasicBlock* merge = function
        ? ir_block_new(function, "merge")
        : NULL;

    bool setup_ok =
        i32 &&
        bool_type &&
        function &&
        entry &&
        merge;

    IRValue* wrong_value = setup_ok
        ? add_value(
            function,
            entry,
            bool_type
        )
        : NULL;

    setup_ok = setup_ok && wrong_value;

    if (setup_ok) {
        setup_ok = ir_block_set_branch(
            entry,
            merge
        );
    }

    IRInstruction* phi = setup_ok
        ? ir_instruction_new(
            function,
            IR_OP_PHI,
            i32,
            NULL,
            0,
            (IRLocation){0, 0}
        )
        : NULL;

    if (!phi ||
        !ir_block_append_instruction(merge, phi)) {
        setup_ok = false;
    }

    if (setup_ok) {
        setup_ok = ir_phi_add_incoming(
            phi,
            wrong_value,
            entry
        );
    }

    if (setup_ok) {
        setup_ok = ir_block_set_return(
            merge,
            phi->result
        );
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(
        "Reject PHI with mismatched incoming type",
        actual,
        false
    );

    ir_module_free(module);
}

typedef enum {
    TERMINATOR_CASE_BRANCH_EXTRA_CONDITION,
    TERMINATOR_CASE_CONDITIONAL_EXTRA_TARGET,
    TERMINATOR_CASE_RETURN_EXTRA_TARGET,
    TERMINATOR_CASE_UNREACHABLE_EXTRA_CONDITION
} TerminatorTestCase;


static void verify_terminator_case(
    const char* name,
    TerminatorTestCase test_case
) {
    IRModule* module = ir_module_new(
        "terminator_test"
    );

    if (!module) {
        check_result(name, false, false);
        return;
    }

    IRType* i32 = ir_type_get_primitive(
        module,
        IR_TYPE_I32
    );

    IRType* bool_type = ir_type_get_primitive(
        module,
        IR_TYPE_BOOL
    );

    IRFunction* function = ir_function_new(
        module,
        "test_terminator",
        i32,
        false
    );

    IRValue* condition = function
        ? ir_function_add_parameter(
            function,
            "condition",
            bool_type
        )
        : NULL;

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    bool setup_ok =
        i32 &&
        bool_type &&
        function &&
        condition &&
        entry;

    IRBasicBlock* left = NULL;
    IRBasicBlock* right = NULL;

    if (setup_ok &&
        test_case == TERMINATOR_CASE_BRANCH_EXTRA_CONDITION) {

        left = ir_block_new(function, "left");

        IRValue* value = left
            ? add_value(function, left, i32)
            : NULL;

        setup_ok = left &&
            value &&
            ir_block_set_branch(entry, left) &&
            ir_block_set_return(left, value);

        if (setup_ok) {
            entry->terminator->condition = condition;
        }
    }

    if (setup_ok &&
        test_case == TERMINATOR_CASE_CONDITIONAL_EXTRA_TARGET) {

        left = ir_block_new(function, "left");
        right = ir_block_new(function, "right");

        IRValue* left_value = left
            ? add_value(function, left, i32)
            : NULL;

        IRValue* right_value = right
            ? add_value(function, right, i32)
            : NULL;

        setup_ok =
            left &&
            right &&
            left_value &&
            right_value &&
            ir_block_set_conditional_branch(
                entry,
                condition,
                left,
                right
            ) &&
            ir_block_set_return(left, left_value) &&
            ir_block_set_return(right, right_value);

        if (setup_ok) {
            entry->terminator->target = left;
        }
    }

    if (setup_ok &&
        test_case == TERMINATOR_CASE_RETURN_EXTRA_TARGET) {

        IRValue* value = add_value(
            function,
            entry,
            i32
        );

        setup_ok = value &&
            ir_block_set_return(entry, value);

        if (setup_ok) {
            entry->terminator->target = entry;
        }
    }

    if (setup_ok &&
        test_case == TERMINATOR_CASE_UNREACHABLE_EXTRA_CONDITION) {

        setup_ok = ir_block_set_unreachable(entry);

        if (setup_ok) {
            entry->terminator->condition = condition;
        }
    }

    bool actual = setup_ok &&
        ir_verify_module(module, NULL);

    check_result(name, actual, false);

    ir_module_free(module);
}


static void test_terminator_payload_validation(void) {
    verify_terminator_case(
        "Reject BRANCH with extra condition",
        TERMINATOR_CASE_BRANCH_EXTRA_CONDITION
    );

    verify_terminator_case(
        "Reject CONDITIONAL_BRANCH with extra target",
        TERMINATOR_CASE_CONDITIONAL_EXTRA_TARGET
    );

    verify_terminator_case(
        "Reject RETURN with extra target",
        TERMINATOR_CASE_RETURN_EXTRA_TARGET
    );

    verify_terminator_case(
        "Reject UNREACHABLE with extra condition",
        TERMINATOR_CASE_UNREACHABLE_EXTRA_CONDITION
    );
}

static void test_constant_payload_validation(void) {
    IRModule* module = ir_module_new("constant_payload_test");

    if (!module) {
        check_result(
            "Create constant payload test module",
            false,
            true
        );
        return;
    }

    IRType* i32 = ir_type_get_primitive(module, IR_TYPE_I32);

    IRFunction* function = ir_function_new(
        module,
        "test",
        i32,
        false
    );

    IRBasicBlock* entry = function
        ? ir_block_new(function, "entry")
        : NULL;

    IRInstruction* constant = function
        ? ir_instruction_new(
            function,
            IR_OP_CONSTANT,
            i32,
            NULL,
            0,
            (IRLocation){1, 1}
        )
        : NULL;

    bool setup_ok = i32 &&
        entry &&
        constant &&
        ir_instruction_set_signed_constant(constant, 42) &&
        ir_block_append_instruction(entry, constant) &&
        ir_block_set_return(entry, constant->result);

    check_result(
        "Accept valid signed integer constant",
        setup_ok && ir_verify_module(module, NULL),
        true
    );

    if (setup_ok) {
        constant->constant_kind = IR_CONSTANT_UNSIGNED_INTEGER;

        check_result(
            "Reject constant with mismatched payload kind",
            ir_verify_module(module, NULL),
            false
        );

        constant->constant_kind = IR_CONSTANT_SIGNED_INTEGER;
        constant->has_constant_value = false;

        check_result(
            "Reject constant with missing payload flag",
            ir_verify_module(module, NULL),
            false
        );
    }

    ir_module_free(module);
}

int main(void) {
    printf("===== IR VERIFIER TESTS =====\n\n");

    test_wrong_return_type();
    test_void_return_value();
    test_missing_return_value();
    test_valid_void_return();

    test_invalid_phi_predecessor();
    test_missing_phi_predecessor();

    test_duplicate_ssa_id();
    test_ssa_id_out_of_range();

    test_use_before_definition();
    test_non_dominating_definition();
    test_valid_dominating_definition();
    test_valid_phi_edge_dominance();
    test_invalid_phi_edge_dominance();

    test_opcode_validation();
    test_call_target_assignment();
    test_call_verification();
    test_get_element_ptr();
    test_memory_pointer_validation();
    test_cast_validation();

    test_phi_type_validation();
    test_terminator_payload_validation();
    test_constant_payload_validation();

    printf("\n=============================\n");
    printf("Passed: %d\n", passed);
    printf("Failed: %d\n", failed);
    printf("=============================\n");

    return failed == 0 ? 0 : 1;
}
