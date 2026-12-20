
#include "ir.h"

#include <stdlib.h>
#include <string.h>
#include <stdint.h>

/* =====================================================
   Internal helpers
   ===================================================== */

static char* ir_string_copy(const char* source) {
    if (!source) {
        return NULL;
    }

    size_t length = strlen(source);

    char* copy = malloc(length + 1);

    if (!copy) {
        return NULL;
    }

    memcpy(copy, source, length + 1);

    return copy;
}

static bool ir_type_is_valid(const IRType* type) {
    return type != NULL;
}

static bool ir_function_has_block(
    const IRFunction* function,
    const IRBasicBlock* block
) {
    if (!function || !block) {
        return false;
    }

    for (
        const IRBasicBlock* current = function->first_block;
        current;
        current = current->next
    ) {
        if (current == block) {
            return true;
        }
    }

    return false;
}

static bool ir_function_has_value(
    const IRFunction* function,
    const IRValue* value
) {
    if (!function || !value) {
        return false;
    }

    /* Check function parameters */
    for (
        const IRParameter* parameter = function->parameters;
        parameter;
        parameter = parameter->next
    ) {
        if (parameter->value == value) {
            return true;
        }
    }

    /* Check instruction results */
    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->result == value) {
                return true;
            }
        }
    }

    return false;
}

static bool ir_type_is_equal(
    const IRType* left,
    const IRType* right
) {
    return left == right;
}

static bool ir_module_has_function(
    const IRModule* module,
    const IRFunction* target
) {
    if (!module || !target) {
        return false;
    }

    for (
        const IRFunction* function = module->functions;
        function;
        function = function->next
    ) {
        if (function == target) {
            return true;
        }
    }

    return false;
}

/* =====================================================
   Memory destruction
   ===================================================== */

static void ir_type_free(IRType* type) {
    while (type) {
        IRType* next = type->next;

        IRTypeField* field = type->fields;

        while (field) {
            IRTypeField* field_next = field->next;

            free(field->name);
            free(field);

            field = field_next;
        }

        IREnumVariant* variant = type->variants;

        while (variant) {
            IREnumVariant* variant_next = variant->next;

            free(variant->name);
            free(variant->payload_types);
            free(variant);

            variant = variant_next;
        }

        free(type->name);
        free(type);

        type = next;
    }
}

static void ir_instruction_free(IRInstruction* instruction) {
    while (instruction) {
        IRInstruction* next = instruction->next;

        free(instruction->result);
        free(instruction->operands);

        IRPhiIncoming* incoming = instruction->phi_incoming;

        while (incoming) {
            IRPhiIncoming* incoming_next = incoming->next;

            free(incoming);

            incoming = incoming_next;
        }

        free(instruction);

        instruction = next;
    }
}

static void ir_block_free(IRBasicBlock* block) {
    while (block) {
        IRBasicBlock* next = block->next;

        ir_instruction_free(block->first_instruction);

        free(block->terminator);
        free(block->name);
        free(block);

        block = next;
    }
}

static void ir_function_free(IRFunction* function) {
    while (function) {
        IRFunction* next = function->next;

        IRParameter* parameter = function->parameters;

        while (parameter) {
            IRParameter* parameter_next = parameter->next;

            free(parameter->name);
            free(parameter->value);
            free(parameter);

            parameter = parameter_next;
        }

        ir_block_free(function->first_block);

        free(function->name);
        free(function);

        function = next;
    }
}

/* =====================================================
   Module lifecycle
   ===================================================== */

IRModule* ir_module_new(const char* name) {
    if (!name) {
        return NULL;
    }

    IRModule* module = calloc(1, sizeof(IRModule));

    if (!module) {
        return NULL;
    }

    module->name = ir_string_copy(name);

    if (!module->name) {
        free(module);
        return NULL;
    }

    return module;
}

void ir_module_free(IRModule* module) {
    if (!module) {
        return;
    }

    ir_function_free(module->functions);
    ir_type_free(module->types);

    free(module->name);
    free(module);
}

/* =====================================================
   Type construction
   ===================================================== */

static IRType* ir_type_create(
    IRModule* module,
    IRTypeKind kind,
    const char* name
) {
    if (!module) {
        return NULL;
    }

    IRType* type = calloc(1, sizeof(IRType));

    if (!type) {
        return NULL;
    }

    type->kind = kind;

    if (name) {
        type->name = ir_string_copy(name);

        if (!type->name) {
            free(type);
            return NULL;
        }
    }

    type->next = module->types;
    module->types = type;

    return type;
}

IRType* ir_type_get_primitive(
    IRModule* module,
    IRTypeKind kind
) {
    if (!module || kind > IR_TYPE_ANY) {
        return NULL;
    }

    if (kind == IR_TYPE_POINTER ||
        kind == IR_TYPE_ARRAY ||
        kind == IR_TYPE_STRUCT ||
        kind == IR_TYPE_ENUM) {
        return NULL;
    }

    for (IRType* type = module->types; type; type = type->next) {
        if (type->kind == kind) {
            return type;
        }
    }

    static const char* names[] = {
        "void",
        "bool",
        "char",
        "string",

        "i8",
        "i16",
        "i32",
        "i64",

        "u8",
        "u16",
        "u32",
        "u64",

        "f32",
        "f64",

        NULL,
        NULL,
        NULL,
        NULL,

        "any"
    };

    return ir_type_create(
        module,
        kind,
        names[kind]
    );
}

IRType* ir_type_new_pointer(
    IRModule* module,
    IRType* element_type
) {
    if (!module ||
        !ir_type_is_valid(element_type)) {
        return NULL;
    }

    /*
     * Reuse an existing pointer type
     * when it points to the same element type.
     */
    for (
        IRType* type = module->types;
        type;
        type = type->next
    ) {
        if (type->kind == IR_TYPE_POINTER &&
            type->element_type == element_type) {
            return type;
        }
    }

    /*
     * Create a new pointer type only
     * when no matching type exists.
     */
    IRType* type = ir_type_create(
        module,
        IR_TYPE_POINTER,
        NULL
    );

    if (!type) {
        return NULL;
    }

    type->element_type = element_type;

    return type;
}

IRType* ir_type_new_array(
    IRModule* module,
    IRType* element_type,
    size_t array_size
) {
    if (!module ||
        !ir_type_is_valid(element_type) ||
        array_size == 0) {
        return NULL;
    }

    /*
     * Reuse an existing array type with the same
     * element type and size.
     */
    for (IRType* current = module->types;
         current;
         current = current->next) {

        if (current->kind == IR_TYPE_ARRAY &&
            current->element_type == element_type &&
            current->array_size == array_size) {
            return current;
        }
    }

    IRType* type = ir_type_create(
        module,
        IR_TYPE_ARRAY,
        NULL
    );

    if (!type) {
        return NULL;
    }

    type->element_type = element_type;
    type->array_size = array_size;

    return type;
}

IRType* ir_type_new_struct(
    IRModule* module,
    const char* name
) {
    if (!name || !name[0]) {
        return NULL;
    }

    return ir_type_create(
        module,
        IR_TYPE_STRUCT,
        name
    );
}

IRType* ir_type_new_enum(
    IRModule* module,
    const char* name
) {
    if (!name || !name[0]) {
        return NULL;
    }

    return ir_type_create(
        module,
        IR_TYPE_ENUM,
        name
    );
}

bool ir_type_add_field(
    IRType* type,
    const char* name,
    IRType* field_type
) {
    if (!type ||
        type->kind != IR_TYPE_STRUCT ||
        !name ||
        !name[0] ||
        !field_type) {
        return false;
    }

    for (IRTypeField* field = type->fields;
         field;
         field = field->next) {
        if (strcmp(field->name, name) == 0) {
            return false;
        }
    }

    IRTypeField* field = calloc(1, sizeof(IRTypeField));

    if (!field) {
        return false;
    }

    field->name = ir_string_copy(name);

    if (!field->name) {
        free(field);
        return false;
    }

    field->type = field_type;

    if (!type->fields) {
        type->fields = field;
        return true;
    }

    IRTypeField* last = type->fields;

    while (last->next) {
        last = last->next;
    }

    last->next = field;

    return true;
}

bool ir_type_add_variant(
    IRType* type,
    const char* name,
    IRType** payload_types,
    size_t payload_count
) {
    if (!type ||
        type->kind != IR_TYPE_ENUM ||
        !name ||
        !name[0] ||
        (payload_count > 0 && !payload_types)) {
        return false;
    }

    for (IREnumVariant* variant = type->variants;
         variant;
         variant = variant->next) {
        if (strcmp(variant->name, name) == 0) {
            return false;
        }
    }

    IREnumVariant* variant = calloc(1, sizeof(IREnumVariant));

    if (!variant) {
        return false;
    }

    variant->name = ir_string_copy(name);

    if (!variant->name) {
        free(variant);
        return false;
    }

    if (payload_count > 0) {
        if (payload_count > SIZE_MAX / sizeof(IRType*)) {
            free(variant->name);
            free(variant);
            return false;
        }

        variant->payload_types = malloc(
            payload_count * sizeof(IRType*)
        );

        if (!variant->payload_types) {
            free(variant->name);
            free(variant);
            return false;
        }

        for (size_t i = 0; i < payload_count; i++) {
            if (!payload_types[i]) {
                free(variant->payload_types);
                free(variant->name);
                free(variant);
                return false;
            }

            variant->payload_types[i] = payload_types[i];
        }
    }

    variant->payload_count = payload_count;

    if (!type->variants) {
        type->variants = variant;
        return true;
    }

    IREnumVariant* last = type->variants;

    while (last->next) {
        last = last->next;
    }

    last->next = variant;

    return true;
}

/* =====================================================
   Function construction
   ===================================================== */

IRFunction* ir_function_new(
    IRModule* module,
    const char* name,
    IRType* return_type,
    bool is_external
) {
    if (!module ||
        !name ||
        !name[0] ||
        !return_type) {
        return NULL;
    }

    for (IRFunction* current = module->functions;
         current;
         current = current->next) {
        if (strcmp(current->name, name) == 0) {
            return NULL;
        }
    }

    IRFunction* function = calloc(1, sizeof(IRFunction));

    if (!function) {
        return NULL;
    }

    function->name = ir_string_copy(name);

    if (!function->name) {
        free(function);
        return NULL;
    }

    function->return_type = return_type;
    function->is_external = is_external;

    if (!module->functions) {
        module->functions = function;
    } else {
        module->last_function->next = function;
    }

    module->last_function = function;

    return function;
}

IRValue* ir_function_add_parameter(
    IRFunction* function,
    const char* name,
    IRType* type
) {
    if (!function ||
        !name ||
        !name[0] ||
        !type ||
        (!function->is_external && function->first_block != NULL)) {
        return NULL;
    }

    for (IRParameter* current = function->parameters;
         current;
         current = current->next) {
        if (strcmp(current->name, name) == 0) {
            return NULL;
        }
    }

    IRParameter* parameter = calloc(1, sizeof(IRParameter));

    if (!parameter) {
        return NULL;
    }

    parameter->name = ir_string_copy(name);

    if (!parameter->name) {
        free(parameter);
        return NULL;
    }

    IRValue* value = calloc(1, sizeof(IRValue));

    if (!value) {
        free(parameter->name);
        free(parameter);
        return NULL;
    }

    value->id = function->next_value_id++;
    value->type = type;
    value->kind = IR_VALUE_PARAMETER;

    parameter->value = value;

    if (!function->parameters) {
        function->parameters = parameter;
    } else {
        IRParameter* last = function->parameters;

        while (last->next) {
            last = last->next;
        }

        last->next = parameter;
    }

    function->parameter_count++;

    return value;
}

/* =====================================================
   Basic block construction
   ===================================================== */

IRBasicBlock* ir_block_new(
    IRFunction* function,
    const char* name
) {
    if (!function || !name || !name[0]) {
        return NULL;
    }

    for (IRBasicBlock* current = function->first_block;
         current;
         current = current->next) {
        if (strcmp(current->name, name) == 0) {
            return NULL;
        }
    }

    IRBasicBlock* block = calloc(1, sizeof(IRBasicBlock));

    if (!block) {
        return NULL;
    }

    block->name = ir_string_copy(name);

    if (!block->name) {
        free(block);
        return NULL;
    }

    block->id = function->next_block_id++;

    if (!function->first_block) {
        function->first_block = block;
    } else {
        function->last_block->next = block;
    }

    function->last_block = block;

    return block;
}

/* =====================================================
   Instruction construction
   ===================================================== */

IRInstruction* ir_instruction_new(
    IRFunction* function,
    IROpcode opcode,
    IRType* result_type,
    IRValue** operands,
    size_t operand_count,
    IRLocation location
) {
    if (!function ||
        opcode > IR_OP_PHI ||
        (operand_count > 0 && !operands)) {
        return NULL;
    }

    IRInstruction* instruction = calloc(
        1,
        sizeof(IRInstruction)
    );

    if (!instruction) {
        return NULL;
    }

    instruction->opcode = opcode;
    instruction->location = location;

    if (operand_count > 0) {
        if (operand_count > SIZE_MAX / sizeof(IRValue*)) {
            free(instruction);
            return NULL;
        }

        instruction->operands = malloc(
            operand_count * sizeof(IRValue*)
        );

        if (!instruction->operands) {
            free(instruction);
            return NULL;
        }

        for (size_t i = 0; i < operand_count; i++) {
            if (!operands[i]) {
                free(instruction->operands);
                free(instruction);
                return NULL;
            }

            instruction->operands[i] = operands[i];
        }
    }

    instruction->operand_count = operand_count;

    if (result_type) {
        instruction->result = calloc(1, sizeof(IRValue));

        if (!instruction->result) {
            free(instruction->operands);
            free(instruction);
            return NULL;
        }

        instruction->result->id = function->next_value_id++;
        instruction->result->type = result_type;
        instruction->result->kind = IR_VALUE_INSTRUCTION;
    }

    return instruction;
}

static bool ir_instruction_can_set_constant(
    const IRInstruction* instruction
) {
    return instruction &&
        instruction->opcode == IR_OP_CONSTANT &&
        instruction->result &&
        instruction->result->type &&
        !instruction->has_constant_value &&
        instruction->constant_kind == IR_CONSTANT_NONE;
}

bool ir_instruction_set_signed_constant(
    IRInstruction* instruction,
    int64_t value
) {
    if (!ir_instruction_can_set_constant(instruction)) {
        return false;
    }

    IRTypeKind kind = instruction->result->type->kind;

    if (kind != IR_TYPE_I8 &&
        kind != IR_TYPE_I16 &&
        kind != IR_TYPE_I32 &&
        kind != IR_TYPE_I64) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_SIGNED_INTEGER;
    instruction->constant_value.signed_integer = value;
    instruction->has_constant_value = true;

    return true;
}

bool ir_instruction_set_unsigned_constant(
    IRInstruction* instruction,
    uint64_t value
) {
    if (!ir_instruction_can_set_constant(instruction)) {
        return false;
    }

    IRTypeKind kind = instruction->result->type->kind;

    if (kind != IR_TYPE_U8 &&
        kind != IR_TYPE_U16 &&
        kind != IR_TYPE_U32 &&
        kind != IR_TYPE_U64) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_UNSIGNED_INTEGER;
    instruction->constant_value.unsigned_integer = value;
    instruction->has_constant_value = true;

    return true;
}

bool ir_instruction_set_float_constant(
    IRInstruction* instruction,
    double value
) {
    if (!ir_instruction_can_set_constant(instruction)) {
        return false;
    }

    IRTypeKind kind = instruction->result->type->kind;

    if (kind != IR_TYPE_F32 &&
        kind != IR_TYPE_F64) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_FLOAT;
    instruction->constant_value.floating_point = value;
    instruction->has_constant_value = true;

    return true;
}

bool ir_instruction_set_bool_constant(
    IRInstruction* instruction,
    bool value
) {
    if (!ir_instruction_can_set_constant(instruction) ||
        instruction->result->type->kind != IR_TYPE_BOOL) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_BOOL;
    instruction->constant_value.boolean = value;
    instruction->has_constant_value = true;

    return true;
}

bool ir_instruction_set_char_constant(
    IRInstruction* instruction,
    char value
) {
    if (!ir_instruction_can_set_constant(instruction) ||
        instruction->result->type->kind != IR_TYPE_CHAR) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_CHAR;
    instruction->constant_value.character = value;
    instruction->has_constant_value = true;

    return true;
}

bool ir_instruction_set_string_constant(
    IRInstruction* instruction,
    const char* value
) {
    if (!ir_instruction_can_set_constant(instruction) ||
        instruction->result->type->kind != IR_TYPE_STRING ||
        !value) {
        return false;
    }

    instruction->constant_kind = IR_CONSTANT_STRING;
    instruction->constant_value.string_value = value;
    instruction->has_constant_value = true;
    return true;
}

bool ir_instruction_set_callee(
    IRInstruction* instruction,
    IRFunction* callee
) {
    if (!instruction ||
        instruction->opcode != IR_OP_CALL ||
        !callee ||
        instruction->callee) {
        return false;
    }

    instruction->callee = callee;

    return true;
}

bool ir_block_append_instruction(
    IRBasicBlock* block,
    IRInstruction* instruction
) {
    if (!block ||
        !instruction ||
        block->terminator) {
        return false;
    }

    if (!block->first_instruction) {
        block->first_instruction = instruction;
    } else {
        block->last_instruction->next = instruction;
    }

    block->last_instruction = instruction;

    return true;
}

/* =====================================================
   Phi instructions
   ===================================================== */

bool ir_phi_add_incoming(
    IRInstruction* instruction,
    IRValue* value,
    IRBasicBlock* block
) {
    if (!instruction ||
        instruction->opcode != IR_OP_PHI ||
        !instruction->result ||
        !value ||
        !block ||
        !ir_type_is_equal(instruction->result->type, value->type)) {
        return false;
    }

    for (IRPhiIncoming* current = instruction->phi_incoming;
         current;
         current = current->next) {
        if (current->block == block) {
            return false;
        }
    }

    IRPhiIncoming* incoming = calloc(1, sizeof(IRPhiIncoming));

    if (!incoming) {
        return false;
    }

    incoming->value = value;
    incoming->block = block;

    if (!instruction->phi_incoming) {
        instruction->phi_incoming = incoming;
    } else {
        IRPhiIncoming* last = instruction->phi_incoming;

        while (last->next) {
            last = last->next;
        }

        last->next = incoming;
    }

    return true;
}

/* =====================================================
   Terminators
   ===================================================== */

static bool ir_block_set_terminator(
    IRBasicBlock* block,
    IRTerminator* terminator
) {
    if (!block || !terminator || block->terminator) {
        free(terminator);
        return false;
    }

    block->terminator = terminator;

    return true;
}

bool ir_block_set_branch(
    IRBasicBlock* block,
    IRBasicBlock* target
) {
    if (!block || !target) {
        return false;
    }

    IRTerminator* terminator = calloc(1, sizeof(IRTerminator));

    if (!terminator) {
        return false;
    }

    terminator->kind = IR_TERM_BRANCH;
    terminator->target = target;

    return ir_block_set_terminator(block, terminator);
}

bool ir_block_set_conditional_branch(
    IRBasicBlock* block,
    IRValue* condition,
    IRBasicBlock* true_target,
    IRBasicBlock* false_target
) {
    if (!block ||
        !condition ||
        !true_target ||
        !false_target ||
        !condition->type ||
        condition->type->kind != IR_TYPE_BOOL) {
        return false;
    }

    IRTerminator* terminator = calloc(1, sizeof(IRTerminator));

    if (!terminator) {
        return false;
    }

    terminator->kind = IR_TERM_CONDITIONAL_BRANCH;
    terminator->condition = condition;
    terminator->true_target = true_target;
    terminator->false_target = false_target;

    return ir_block_set_terminator(block, terminator);
}

bool ir_block_set_return(
    IRBasicBlock* block,
    IRValue* value
) {
    if (!block) {
        return false;
    }

    IRTerminator* terminator = calloc(1, sizeof(IRTerminator));

    if (!terminator) {
        return false;
    }

    terminator->kind = IR_TERM_RETURN;
    terminator->return_value = value;

    return ir_block_set_terminator(block, terminator);
}

bool ir_block_set_unreachable(
    IRBasicBlock* block
) {
    if (!block) {
        return false;
    }

    IRTerminator* terminator = calloc(1, sizeof(IRTerminator));

    if (!terminator) {
        return false;
    }

    terminator->kind = IR_TERM_UNREACHABLE;

    return ir_block_set_terminator(block, terminator);
}

/* =====================================================
   Verification
   ===================================================== */

static bool ir_verify_error(
    FILE* output,
    const char* message,
    const char* name
) {
    if (output) {
        fprintf(
            output,
            "[IR Error] %s: %s\n",
            message,
            name ? name : "unknown"
        );
    }

    return false;
}

static bool ir_type_is_integer(const IRType* type) {
    if (!type) {
        return false;
    }

    return type->kind >= IR_TYPE_I8 &&
           type->kind <= IR_TYPE_U64;
}

static bool ir_type_is_float(const IRType* type) {
    if (!type) {
        return false;
    }

    return type->kind == IR_TYPE_F32 ||
           type->kind == IR_TYPE_F64;
}

static bool ir_type_is_numeric(const IRType* type) {
    return ir_type_is_integer(type) ||
           ir_type_is_float(type);
}

static bool ir_type_is_scalar(const IRType* type) {
    if (!type) {
        return false;
    }

    return ir_type_is_numeric(type) ||
           type->kind == IR_TYPE_BOOL ||
           type->kind == IR_TYPE_CHAR ||
           type->kind == IR_TYPE_STRING ||
           type->kind == IR_TYPE_POINTER ||
           type->kind == IR_TYPE_ENUM;
}

static bool ir_type_is_cast_numeric(
    const IRType* type
) {
    return type &&
        (
            ir_type_is_integer(type) ||
            ir_type_is_float(type) ||
            type->kind == IR_TYPE_CHAR
        );
}


static bool ir_type_is_valid_cast(
    const IRType* source,
    const IRType* target
) {
    if (source && target &&
        (source->kind == IR_TYPE_STRING || 
         source->kind == IR_TYPE_POINTER) &&
         target->kind == IR_TYPE_POINTER) {
        return true;
    }

    if (source && target &&
        ir_type_is_integer(source) &&
        target->kind == IR_TYPE_POINTER) {
        return true;
    }

    if (source && target &&
        source->kind == IR_TYPE_POINTER &&
        target->kind == IR_TYPE_STRING) {
        return true;
    }

    return ir_type_is_cast_numeric(source) &&
        ir_type_is_cast_numeric(target);
}

static bool ir_instruction_has_arity(
    const IRInstruction* instruction,
    size_t expected
) {
    return instruction &&
           instruction->operand_count == expected;
}

static bool ir_instruction_has_result(
    const IRInstruction* instruction
) {
    return instruction &&
           instruction->result &&
           instruction->result->type &&
           instruction->result->type->kind != IR_TYPE_VOID;
}

static bool ir_instruction_has_no_result(
    const IRInstruction* instruction
) {
    return instruction && !instruction->result;
}

static bool ir_instruction_operands_have_same_type(
    const IRInstruction* instruction
) {
    if (!instruction ||
        instruction->operand_count < 2) {
        return false;
    }

    IRType* type = instruction->operands[0]->type;

    for (size_t i = 1;
         i < instruction->operand_count;
         i++) {
        if (instruction->operands[i]->type != type) {
            return false;
        }
    }

    return true;
}

static bool ir_verify_instruction(
    const IRModule* module,
    const IRInstruction* instruction,
    FILE* output,
    const char* block_name
) {
    if (!instruction ||
        instruction->opcode < IR_OP_CONSTANT ||
        instruction->opcode > IR_OP_PHI) {
        return ir_verify_error(
            output,
            "Unknown instruction opcode",
            block_name
        );
    }

    if (instruction->opcode != IR_OP_CALL &&
        instruction->callee) {
        return ir_verify_error(
            output,
            "Non-CALL instruction has a callee",
            block_name
        );
    }

    const IRType* result_type =
        instruction->result
            ? instruction->result->type
            : NULL;

    switch (instruction->opcode) {
        case IR_OP_CONSTANT:
            if (!ir_instruction_has_arity(instruction, 0) ||
                !ir_instruction_has_result(instruction)) {
                break;
            }

            if (instruction->has_constant_value) {
                IRTypeKind kind = result_type->kind;

                bool valid_constant =
                    (
                        instruction->constant_kind ==
                            IR_CONSTANT_SIGNED_INTEGER &&
                        (
                            kind == IR_TYPE_I8 ||
                            kind == IR_TYPE_I16 ||
                            kind == IR_TYPE_I32 ||
                            kind == IR_TYPE_I64
                        )
                    ) ||
                    (
                        instruction->constant_kind ==
                            IR_CONSTANT_UNSIGNED_INTEGER &&
                        (
                            kind == IR_TYPE_U8 ||
                            kind == IR_TYPE_U16 ||
                            kind == IR_TYPE_U32 ||
                            kind == IR_TYPE_U64
                        )
                    ) ||
                    (
                        instruction->constant_kind ==
                            IR_CONSTANT_FLOAT &&
                        (
                            kind == IR_TYPE_F32 ||
                            kind == IR_TYPE_F64
                        )
                    ) ||
                    (
                        instruction->constant_kind ==
                            IR_CONSTANT_BOOL &&
                        kind == IR_TYPE_BOOL
                    ) ||
                    (
                        instruction->constant_kind ==
                            IR_CONSTANT_CHAR &&
                        kind == IR_TYPE_CHAR
                    ) ||
                    (
                        instruction->constant_kind == 
                            IR_CONSTANT_STRING &&
                        kind == IR_TYPE_STRING
                    );

                if (!valid_constant) {
                    break;
                }
            } else if (instruction->constant_kind !=
                       IR_CONSTANT_NONE) {
                break;
            }

            return true;

        case IR_OP_ADD:
        case IR_OP_SUB:
        case IR_OP_MUL:
        case IR_OP_DIV:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                ir_type_is_numeric(instruction->operands[0]->type) &&
                ir_instruction_operands_have_same_type(instruction) &&
                result_type == instruction->operands[0]->type) {
                return true;
            }
            break;

        case IR_OP_MOD:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                ir_type_is_numeric(instruction->operands[0]->type) &&
                ir_instruction_operands_have_same_type(instruction) &&
                result_type == instruction->operands[0]->type) {
                return true;
            }
            break;

        case IR_OP_NEGATE:
            if (ir_instruction_has_arity(instruction, 1) &&
                ir_instruction_has_result(instruction) &&
                ir_type_is_numeric(instruction->operands[0]->type) &&
                result_type == instruction->operands[0]->type) {
                return true;
            }
            break;

        case IR_OP_EQUAL:
        case IR_OP_NOT_EQUAL:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                ir_type_is_scalar(instruction->operands[0]->type) &&
                ir_instruction_operands_have_same_type(instruction) &&
                result_type->kind == IR_TYPE_BOOL) {
                return true;
            }
            break;

        case IR_OP_LESS:
        case IR_OP_LESS_EQUAL:
        case IR_OP_GREATER:
        case IR_OP_GREATER_EQUAL:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                (ir_type_is_numeric(instruction->operands[0]->type) ||
                 instruction->operands[0]->type->kind == IR_TYPE_CHAR) &&
                ir_instruction_operands_have_same_type(instruction) &&
                result_type->kind == IR_TYPE_BOOL) {
                return true;
            }
            break;

        case IR_OP_LOGICAL_AND:
        case IR_OP_LOGICAL_OR:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                instruction->operands[0]->type->kind == IR_TYPE_BOOL &&
                instruction->operands[1]->type->kind == IR_TYPE_BOOL &&
                result_type->kind == IR_TYPE_BOOL) {
                return true;
            }
            break;

        case IR_OP_LOGICAL_NOT:
            if (ir_instruction_has_arity(instruction, 1) &&
                ir_instruction_has_result(instruction) &&
                instruction->operands[0]->type->kind == IR_TYPE_BOOL &&
                result_type->kind == IR_TYPE_BOOL) {
                return true;
            }
            break;

        case IR_OP_BIT_AND:
        case IR_OP_BIT_OR:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_result(instruction) &&
                ir_type_is_integer(instruction->operands[0]->type) &&
                ir_instruction_operands_have_same_type(instruction) &&
                result_type == instruction->operands[0]->type) {
                return true;
            }
            break;

        case IR_OP_ALLOCA:
            if (ir_instruction_has_arity(instruction, 0) &&
                ir_instruction_has_result(instruction) &&
                result_type->kind == IR_TYPE_POINTER &&
                result_type->element_type) {
                return true;
            }
            break;

        case IR_OP_LOAD:
            if (ir_instruction_has_arity(instruction, 1) &&
                ir_instruction_has_result(instruction) &&
                instruction->operands[0] &&
                instruction->operands[0]->type &&
                instruction->operands[0]->type->kind ==
                    IR_TYPE_POINTER &&
                instruction->operands[0]->type->element_type &&
                ir_type_is_equal(
                    instruction->operands[0]->type->element_type,
                    result_type
                )) {
                return true;
            }
            break;

        case IR_OP_STORE:
            if (ir_instruction_has_arity(instruction, 2) &&
                ir_instruction_has_no_result(instruction) &&
                instruction->operands[0] &&
                instruction->operands[0]->type &&
                instruction->operands[0]->type->kind ==
                    IR_TYPE_POINTER &&
                instruction->operands[0]->type->element_type &&
                instruction->operands[1] &&
                instruction->operands[1]->type &&
                ir_type_is_equal(
                    instruction->operands[0]->type->element_type,
                    instruction->operands[1]->type
                )) {
                return true;
            }
            break;

        case IR_OP_CAST:
            if (ir_instruction_has_arity(instruction, 1) &&
                ir_instruction_has_result(instruction) &&
                instruction->operands[0] &&
                instruction->operands[0]->type &&
                ir_type_is_valid_cast(
                    instruction->operands[0]->type,
                    result_type
                )) {
                return true;
            }
            break;

        case IR_OP_PHI:
            if (ir_instruction_has_arity(instruction, 0) &&
                ir_instruction_has_result(instruction) &&
                result_type->kind != IR_TYPE_VOID &&
                instruction->phi_incoming) {
                return true;
            }
            break;

        case IR_OP_CALL: {
            const IRFunction* callee = instruction->callee;

            if (!callee ||
                !ir_module_has_function(module, callee) ||
                !callee->return_type) {
                break;
            }

            if (instruction->operand_count !=
                callee->parameter_count) {
                break;
            }

            const IRParameter* parameter = callee->parameters;

            bool arguments_valid = true;

            for (size_t i = 0;
                 i < instruction->operand_count;
                 i++) {
                if (!parameter ||
                    !parameter->value ||
                    !parameter->value->type ||
                    !instruction->operands[i] ||
                    !instruction->operands[i]->type ||
                    !ir_type_is_equal(
                        instruction->operands[i]->type,
                        parameter->value->type
                    )) {
                    arguments_valid = false;
                    break;
                }

                parameter = parameter->next;
            }

            if (!arguments_valid || parameter) {
                break;
            }

            if (callee->return_type->kind == IR_TYPE_VOID) {
                if (instruction->result) {
                    break;
                }
            } else {
                if (!instruction->result ||
                    !instruction->result->type ||
                    !ir_type_is_equal(
                        instruction->result->type,
                        callee->return_type
                    )) {
                    break;
                }
            }

            return true;
        }

        case IR_OP_GET_ELEMENT_PTR: {
            if (!ir_instruction_has_result(instruction) ||
                result_type->kind != IR_TYPE_POINTER ||
                !result_type->element_type ||
                instruction->operand_count < 1 ||
                !instruction->operands[0] ||
                !instruction->operands[0]->type ||
                instruction->operands[0]->type->kind != IR_TYPE_POINTER) {
                break;
            }

            const IRType* aggregate_type =
                instruction->operands[0]->type->element_type;

            if (!aggregate_type) {
                break;
            }

            /*
             * Explicit pointer indexing:
             * operand[0] = pointer to element
             * operand[1] = integer index
             * result     = pointer to same element type
             *
             * This also supports pointer-to-array.
             */
            if (instruction->gep_mode ==
                IR_GEP_POINTER_INDEX) {

                if (instruction->operand_count == 2 &&
                    instruction->operands[1] &&
                    instruction->operands[1]->type &&
                    ir_type_is_integer(
                        instruction->operands[1]->type
                    ) &&
                    ir_type_is_equal(
                        aggregate_type,
                        result_type->element_type
                    )) {
                    return true;
                }

                break;
            }

            if (instruction->gep_mode != IR_GEP_DEFAULT) {
                break;
            }

            /*
             * Array element access:
             * operand[0] = pointer to array
             * operand[1] = integer index
             * result     = pointer to array element
             */
            if (aggregate_type->kind == IR_TYPE_ARRAY) {
                if (instruction->operand_count == 2 &&
                    instruction->operands[1] &&
                    instruction->operands[1]->type &&
                    ir_type_is_integer(
                        instruction->operands[1]->type
                    ) &&
                    ir_type_is_equal(
                        aggregate_type->element_type,
                        result_type->element_type
                    )) {
                    return true;
                }

                break;
            }

            /*
             * Pointer element access:
             * operand[0] = pointer to element
             * operand[1] = integer index
             * result     = pointer to element
             */
            if (aggregate_type->kind != IR_TYPE_ARRAY &&
                aggregate_type->kind != IR_TYPE_STRUCT) {

                if (instruction->operand_count == 2 &&
                    instruction->operands[1] &&
                    instruction->operands[1]->type &&
                    ir_type_is_integer(
                        instruction->operands[1]->type
                    ) &&
                    ir_type_is_equal(
                        aggregate_type,
                        result_type->element_type
                    )) {
                    return true;
                }

                break;
            }

            /*
             * Pointer-to-struct element access:
             * operand[0] = pointer to struct
             * operand[1] = integer index
             * result     = pointer to same struct
             */
            if (aggregate_type->kind == IR_TYPE_STRUCT) {

                if (instruction->operand_count == 2 &&
                    instruction->operands[1] &&
                    instruction->operands[1]->type &&
                    ir_type_is_integer(
                        instruction->operands[1]->type
                    ) &&
                    ir_type_is_equal(
                        aggregate_type,
                        result_type->element_type
                    )) {
                    return true;
                }

                /*
                 * Struct field access:
                 * operand[0] = pointer to struct
                 * field_index = static field index
                 * result      = pointer to selected field
                 */
                if (instruction->operand_count == 1) {

                    const IRTypeField* field =
                        aggregate_type->fields;

                    for (
                        size_t i = 0;
                        field && i < instruction->field_index;
                        i++
                    ) {
                        field = field->next;
                    }

                    if (field &&
                        ir_type_is_equal(
                            field->type,
                            result_type->element_type
                        )) {
                        return true;
                    }
                }

                break;
            }

            break;
        }
    }

    return ir_verify_error(
        output,
        "Invalid opcode arity or operand/result types",
        block_name
    );
}

static size_t ir_function_value_id_count(
    const IRFunction* function,
    size_t id
) {
    size_t count = 0;

    for (
        const IRParameter* parameter = function->parameters;
        parameter;
        parameter = parameter->next
    ) {
        if (parameter->value && parameter->value->id == id) {
            count++;
        }
    }

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->result &&
                instruction->result->id == id) {
                count++;
            }
        }
    }

    return count;
}

static bool ir_verify_function_values(
    const IRFunction* function,
    FILE* output
) {
    for (
        const IRParameter* parameter = function->parameters;
        parameter;
        parameter = parameter->next
    ) {
        const IRValue* value = parameter->value;

        if (!value || !value->type ||
            value->kind != IR_VALUE_PARAMETER ||
            value->id >= function->next_value_id) {
            return ir_verify_error(
                output,
                "Invalid parameter SSA value",
                function->name
            );
        }

        if (ir_function_value_id_count(function, value->id) != 1) {
            return ir_verify_error(
                output,
                "Duplicate SSA value ID",
                function->name
            );
        }
    }

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            const IRValue* value = instruction->result;

            if (!value) {
                continue;
            }

            if (!value->type ||
                value->kind != IR_VALUE_INSTRUCTION ||
                value->id >= function->next_value_id) {
                return ir_verify_error(
                    output,
                    "Invalid instruction SSA value",
                    block->name
                );
            }

            if (ir_function_value_id_count(function, value->id) != 1) {
                return ir_verify_error(
                    output,
                    "Duplicate SSA value ID",
                    block->name
                );
            }
        }
    }

    return true;
}

static bool ir_block_targets(
    const IRBasicBlock* source,
    const IRBasicBlock* target
) {
    if (!source || !source->terminator || !target) {
        return false;
    }

    const IRTerminator* terminator = source->terminator;

    switch (terminator->kind) {
        case IR_TERM_BRANCH:
            return terminator->target == target;

        case IR_TERM_CONDITIONAL_BRANCH:
            return terminator->true_target == target ||
                   terminator->false_target == target;

        default:
            return false;
    }
}

static bool ir_block_is_predecessor(
    const IRFunction* function,
    const IRBasicBlock* candidate,
    const IRBasicBlock* target
) {
    return ir_function_has_block(function, candidate) &&
           ir_block_targets(candidate, target);
}

static size_t ir_block_predecessor_count(
    const IRFunction* function,
    const IRBasicBlock* target
) {
    size_t count = 0;

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        if (ir_block_targets(block, target)) {
            count++;
        }
    }

    return count;
}

static bool ir_verify_block(
    const IRModule* module,
    const IRFunction* function,
    const IRBasicBlock* block,
    FILE* output
) {
    if (!block->terminator) {
        return ir_verify_error(
            output,
            "Basic block has no terminator",
            block->name
        );
    }

    bool non_phi_seen = false;

    for (
        const IRInstruction* instruction = block->first_instruction;
        instruction;
        instruction = instruction->next
    ) {
        if (instruction->opcode == IR_OP_PHI) {
            if (non_phi_seen) {
                return ir_verify_error(
                    output,
                    "Phi instruction appears after a non-Phi instruction",
                    block->name
                );
            }

            if (!instruction->result ||
                !instruction->result->type ||
                !instruction->phi_incoming) {
                return ir_verify_error(
                    output,
                    "Invalid Phi instruction",
                    block->name
                );
            }

            for (
                const IRPhiIncoming* incoming = instruction->phi_incoming;
                incoming;
                incoming = incoming->next
            ) {
                if (!incoming->value ||
                    !incoming->value->type ||
                    !ir_function_has_value(
                        function,
                        incoming->value
                    ) ||
                    !incoming->block ||
                    !ir_block_is_predecessor(
                        function,
                        incoming->block,
                        block
                    ) ||
                    !ir_type_is_equal(
                        instruction->result->type,
                        incoming->value->type
                    )) {
                    return ir_verify_error(
                        output,
                        "Invalid Phi incoming value",
                        block->name
                    );
                }

                for (
                    const IRPhiIncoming* previous =
                        instruction->phi_incoming;
                    previous != incoming;
                    previous = previous->next
                ) {
                    if (previous->block == incoming->block) {
                        return ir_verify_error(
                            output,
                            "Duplicate Phi incoming block",
                            block->name
                        );
                    }
                }
            }

            size_t incoming_count = 0;

            for (
                const IRPhiIncoming* incoming =
                    instruction->phi_incoming;
                incoming;
                incoming = incoming->next
            ) {
                incoming_count++;
            }

            if (
                incoming_count !=
                ir_block_predecessor_count(function, block)
            ) {
                return ir_verify_error(
                    output,
                    "Phi incoming count does not match predecessor count",
                    block->name
                );
            }
        } else {
            non_phi_seen = true;
        }

        if (instruction->result && !instruction->result->type) {
            return ir_verify_error(
                output,
                "Instruction result has no type",
                block->name
            );
        }

        if (instruction->operand_count > 0 &&
            !instruction->operands) {
            return ir_verify_error(
                output,
                "Instruction has no operand array",
                block->name
            );
        }

        for (size_t i = 0; i < instruction->operand_count; i++) {
            if (!instruction->operands[i] ||
                !instruction->operands[i]->type ||
                !ir_function_has_value(
                    function,
                    instruction->operands[i]
                )) {
                return ir_verify_error(
                    output,
                    "Instruction uses a value that does not belong to its function",
                    block->name
                );
            }
        }

        if (!ir_verify_instruction(
            module,
            instruction,
            output,
            block->name
        )) {
            return false;
        }
    }

    const IRTerminator* terminator = block->terminator;

    switch (terminator->kind) {
        case IR_TERM_BRANCH:
            if (terminator->condition ||
                terminator->return_value ||
                terminator->true_target ||
                terminator->false_target ||
                !ir_function_has_block(
                    function,
                    terminator->target
                )) {
                return ir_verify_error(
                    output,
                    "Invalid branch terminator",
                    block->name
                );
            }
            break;

        case IR_TERM_CONDITIONAL_BRANCH:
            if (!terminator->condition ||
                !terminator->condition->type ||
                terminator->condition->type->kind != IR_TYPE_BOOL ||
                !ir_function_has_value(
                    function,
                    terminator->condition
                ) ||
                terminator->return_value ||
                terminator->target ||
                !ir_function_has_block(
                    function,
                    terminator->true_target
                ) ||
                !ir_function_has_block(
                    function,
                    terminator->false_target
                )) {
                return ir_verify_error(
                    output,
                    "Invalid conditional branch",
                    block->name
                );
            }
            break;

        case IR_TERM_RETURN:
            if (terminator->condition ||
                terminator->target ||
                terminator->true_target ||
                terminator->false_target) {
                return ir_verify_error(
                    output,
                    "Invalid return terminator",
                    block->name
                );
            }

            if (function->return_type->kind == IR_TYPE_VOID) {
                if (terminator->return_value) {
                    return ir_verify_error(
                        output,
                        "Void function cannot return a value",
                        function->name
                    );
                }
            } else {
                if (!terminator->return_value) {
                    return ir_verify_error(
                        output,
                        "Non-void function must return a value",
                        function->name
                    );
                }

                if (!terminator->return_value->type) {
                    return ir_verify_error(
                        output,
                        "Return value has no type",
                        function->name
                    );
                }

                if (!ir_function_has_value(
                    function,
                    terminator->return_value
                )) {
                    return ir_verify_error(
                        output,
                        "Return value does not belong to function",
                        function->name
                    );
                }

                if (!ir_type_is_equal(
                    terminator->return_value->type,
                    function->return_type
                )) {
                    return ir_verify_error(
                        output,
                        "Return value type does not match function return type",
                        function->name
                    );
                }
            }
            break;

        case IR_TERM_UNREACHABLE:
            if (terminator->condition ||
                terminator->return_value ||
                terminator->target ||
                terminator->true_target ||
                terminator->false_target) {
                return ir_verify_error(
                    output,
                    "Invalid unreachable terminator",
                    block->name
                );
            }
            break;

        default:
            return ir_verify_error(
                output,
                "Unknown terminator",
                block->name
            );
    }

    return true;
}


typedef struct {
    const IRBasicBlock** blocks;
    bool* reachable;
    bool* dominators;
    size_t count;
} IRDominanceInfo;

static size_t ir_dominance_block_index(
    const IRDominanceInfo* info,
    const IRBasicBlock* block
) {
    for (size_t i = 0; i < info->count; i++) {
        if (info->blocks[i] == block) {
            return i;
        }
    }

    return SIZE_MAX;
}

static bool ir_dominance_has_edge(
    const IRBasicBlock* source,
    const IRBasicBlock* target
) {
    if (!source || !source->terminator) {
        return false;
    }

    const IRTerminator* terminator = source->terminator;

    if (terminator->kind == IR_TERM_BRANCH) {
        return terminator->target == target;
    }

    if (terminator->kind == IR_TERM_CONDITIONAL_BRANCH) {
        return terminator->true_target == target ||
               terminator->false_target == target;
    }

    return false;
}

static bool ir_dominance_build(
    const IRFunction* function,
    IRDominanceInfo* info
) {
    memset(info, 0, sizeof(*info));

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        info->count++;
    }

    if (info->count == 0 ||
        info->count > SIZE_MAX / info->count) {
        return false;
    }

    info->blocks = calloc(
        info->count,
        sizeof(*info->blocks)
    );

    info->reachable = calloc(
        info->count,
        sizeof(*info->reachable)
    );

    info->dominators = calloc(
        info->count * info->count,
        sizeof(*info->dominators)
    );

    size_t* queue = calloc(
        info->count,
        sizeof(*queue)
    );

    if (!info->blocks ||
        !info->reachable ||
        !info->dominators ||
        !queue) {
        free(info->blocks);
        free(info->reachable);
        free(info->dominators);
        free(queue);

        memset(info, 0, sizeof(*info));
        return false;
    }

    size_t index = 0;

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        info->blocks[index++] = block;
    }

    /* Find reachable blocks using CFG traversal. */

    size_t head = 0;
    size_t tail = 0;

    info->reachable[0] = true;
    queue[tail++] = 0;

    while (head < tail) {
        size_t current = queue[head++];

        for (size_t i = 0; i < info->count; i++) {
            if (!info->reachable[i] &&
                ir_dominance_has_edge(
                    info->blocks[current],
                    info->blocks[i]
                )) {
                info->reachable[i] = true;
                queue[tail++] = i;
            }
        }
    }

    free(queue);

    /*
     * Initialize dominator sets.
     *
     * Reachable entry:
     *     { entry }
     *
     * Other reachable blocks:
     *     all reachable blocks
     *
     * Unreachable blocks:
     *     { themselves }
     *
     * Treating each unreachable block as an
     * independent root prevents false dominance.
     */

    for (size_t i = 0; i < info->count; i++) {
        for (size_t j = 0; j < info->count; j++) {
            bool dominates = false;

            if (info->reachable[i]) {
                dominates = info->reachable[j];

                if (i == 0) {
                    dominates = j == 0;
                }
            } else {
                dominates = i == j;
            }

            info->dominators[
                i * info->count + j
            ] = dominates;
        }
    }

    /* Iteratively calculate dominator sets. */

    bool changed;

    do {
        changed = false;

        for (size_t block_index = 1;
             block_index < info->count;
             block_index++) {

            if (!info->reachable[block_index]) {
                continue;
            }

            bool* current = &info->dominators[
                block_index * info->count
            ];

            bool* updated = calloc(
                info->count,
                sizeof(*updated)
            );

            if (!updated) {
                free(info->blocks);
                free(info->reachable);
                free(info->dominators);

                memset(info, 0, sizeof(*info));
                return false;
            }

            bool has_predecessor = false;

            for (size_t pred = 0;
                 pred < info->count;
                 pred++) {

                if (!info->reachable[pred] ||
                    !ir_dominance_has_edge(
                        info->blocks[pred],
                        info->blocks[block_index]
                    )) {
                    continue;
                }

                if (!has_predecessor) {
                    for (size_t j = 0;
                         j < info->count;
                         j++) {
                        updated[j] =
                            info->dominators[
                                pred * info->count + j
                            ];
                    }

                    has_predecessor = true;
                } else {
                    for (size_t j = 0;
                         j < info->count;
                         j++) {
                        updated[j] =
                            updated[j] &&
                            info->dominators[
                                pred * info->count + j
                            ];
                    }
                }
            }

            if (has_predecessor) {
                updated[block_index] = true;

                for (size_t j = 0;
                     j < info->count;
                     j++) {
                    if (current[j] != updated[j]) {
                        current[j] = updated[j];
                        changed = true;
                    }
                }
            }

            free(updated);
        }

    } while (changed);

    return true;
}

static void ir_dominance_free(
    IRDominanceInfo* info
) {
    if (!info) {
        return;
    }

    free(info->blocks);
    free(info->reachable);
    free(info->dominators);

    memset(info, 0, sizeof(*info));
}

static bool ir_dominance_block_dominates(
    const IRDominanceInfo* info,
    const IRBasicBlock* definition,
    const IRBasicBlock* use
) {
    size_t definition_index =
        ir_dominance_block_index(info, definition);

    size_t use_index =
        ir_dominance_block_index(info, use);

    if (definition_index == SIZE_MAX ||
        use_index == SIZE_MAX) {
        return false;
    }

    return info->dominators[
        use_index * info->count + definition_index
    ];
}

static bool ir_dominance_value_is_valid_at(
    const IRFunction* function,
    const IRDominanceInfo* info,
    const IRValue* value,
    const IRBasicBlock* use_block,
    const IRInstruction* use_instruction
) {
    if (!value) {
        return false;
    }

    if (value->kind == IR_VALUE_PARAMETER) {
        for (
            const IRParameter* parameter = function->parameters;
            parameter;
            parameter = parameter->next
        ) {
            if (parameter->value == value) {
                return true;
            }
        }

        return false;
    }

    if (value->kind != IR_VALUE_INSTRUCTION) {
        return false;
    }

    const IRBasicBlock* definition_block = NULL;
    const IRInstruction* definition_instruction = NULL;

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction =
                block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->result == value) {
                definition_block = block;
                definition_instruction = instruction;
                break;
            }
        }

        if (definition_block) {
            break;
        }
    }

    if (!definition_block || !definition_instruction) {
        return false;
    }

    size_t use_index = ir_dominance_block_index(
        info,
        use_block
    );

    if (use_index == SIZE_MAX) {
        return false;
    }

    /*
     * Unreachable blocks do not participate in
     * normal cross-block dominance validation.
     *
     * Same-block instruction ordering is still
     * validated below.
     */
    if (!info->reachable[use_index] &&
        definition_block != use_block) {
        return true;
    }

    if (definition_block == use_block) {
        for (
            const IRInstruction* instruction =
                use_block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction == use_instruction) {
                return false;
            }

            if (instruction == definition_instruction) {
                return true;
            }
        }

        /*
         * A NULL use_instruction represents a terminator.
         * Every instruction in its block precedes it.
         */

        return use_instruction == NULL;
    }

    return ir_dominance_block_dominates(
        info,
        definition_block,
        use_block
    );
}

static bool ir_verify_function_dominance(
    const IRFunction* function,
    FILE* output
) {
    IRDominanceInfo info;

    if (!ir_dominance_build(function, &info)) {
        return ir_verify_error(
            output,
            "Failed to build dominance information",
            function->name
        );
    }

    for (
        const IRBasicBlock* block = function->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction =
                block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->opcode == IR_OP_PHI) {
                for (
                    const IRPhiIncoming* incoming =
                        instruction->phi_incoming;
                    incoming;
                    incoming = incoming->next
                ) {
                    if (!ir_dominance_value_is_valid_at(
                        function,
                        &info,
                        incoming->value,
                        incoming->block,
                        NULL
                    )) {
                        ir_dominance_free(&info);

                        return ir_verify_error(
                            output,
                            "Phi incoming value does not dominate predecessor edge",
                            block->name
                        );
                    }
                }

                continue;
            }

            for (size_t i = 0;
                 i < instruction->operand_count;
                 i++) {

                if (!ir_dominance_value_is_valid_at(
                    function,
                    &info,
                    instruction->operands[i],
                    block,
                    instruction
                )) {
                    ir_dominance_free(&info);

                    return ir_verify_error(
                        output,
                        "Instruction uses a value before its definition",
                        block->name
                    );
                }
            }
        }

        const IRTerminator* terminator = block->terminator;

        if (terminator->kind == IR_TERM_CONDITIONAL_BRANCH) {
            if (!ir_dominance_value_is_valid_at(
                function,
                &info,
                terminator->condition,
                block,
                NULL
            )) {
                ir_dominance_free(&info);

                return ir_verify_error(
                    output,
                    "Branch condition is not dominated by its definition",
                    block->name
                );
            }
        }

        if (terminator->kind == IR_TERM_RETURN &&
            terminator->return_value) {

            if (!ir_dominance_value_is_valid_at(
                function,
                &info,
                terminator->return_value,
                block,
                NULL
            )) {
                ir_dominance_free(&info);

                return ir_verify_error(
                    output,
                    "Return value is not dominated by its definition",
                    block->name
                );
            }
        }
    }

    ir_dominance_free(&info);
    return true;
}

bool ir_verify_module(
    const IRModule* module,
    FILE* output
) {
    if (!module) {
        return ir_verify_error(
            output,
            "Module is null",
            NULL
        );
    }

    for (
        const IRFunction* function = module->functions;
        function;
        function = function->next
    ) {
        if (!function->name ||
            !function->return_type) {
            return ir_verify_error(
                output,
                "Invalid function declaration",
                function->name
            );
        }

        if (function->is_external && function->first_block) {
            return ir_verify_error(
                output,
                "External function cannot contain blocks",
                function->name
            );
        }

        if (!function->is_external && !function->first_block) {
            return ir_verify_error(
                output,
                "Function has no basic blocks",
                function->name
            );
        }

        if (!ir_verify_function_values(function, output)) {
            return false;
        }

        for (
            const IRBasicBlock* block = function->first_block;
            block;
            block = block->next
        ) {
            if (!ir_verify_block(module, function, block, output)) {
                return false;
            }
        }

        if (function->is_external) {
            continue;
        }

        if (!ir_verify_function_dominance(function, output)) {
            return false;
        }
    }

    return true;
}
