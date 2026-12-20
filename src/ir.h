
#ifndef MIXALL_IR_H
#define MIXALL_IR_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/* =====================================================
   Forward declarations
   ===================================================== */

typedef struct IRModule IRModule;
typedef struct IRType IRType;
typedef struct IRFunction IRFunction;
typedef struct IRBasicBlock IRBasicBlock;
typedef struct IRInstruction IRInstruction;
typedef struct IRTerminator IRTerminator;
typedef struct IRValue IRValue;

/* =====================================================
   Source location
   ===================================================== */

typedef struct {
    int line;
    int column;
} IRLocation;

/* =====================================================
   Types
   ===================================================== */

typedef enum {
    IR_TYPE_VOID,
    IR_TYPE_BOOL,
    IR_TYPE_CHAR,
    IR_TYPE_STRING,

    IR_TYPE_I8,
    IR_TYPE_I16,
    IR_TYPE_I32,
    IR_TYPE_I64,

    IR_TYPE_U8,
    IR_TYPE_U16,
    IR_TYPE_U32,
    IR_TYPE_U64,

    IR_TYPE_F32,
    IR_TYPE_F64,

    IR_TYPE_POINTER,
    IR_TYPE_ARRAY,

    IR_TYPE_STRUCT,
    IR_TYPE_ENUM,

    IR_TYPE_ANY
} IRTypeKind;

typedef struct IRTypeField {
    char* name;
    IRType* type;

    struct IRTypeField* next;
} IRTypeField;

typedef struct IREnumVariant {
    char* name;
    IRType** payload_types;
    size_t payload_count;

    struct IREnumVariant* next;
} IREnumVariant;

struct IRType {
    IRTypeKind kind;

    char* name;

    IRType* element_type;
    size_t array_size;

    IRTypeField* fields;
    IREnumVariant* variants;

    IRType* next;
};

/* =====================================================
   Values
   ===================================================== */

typedef enum {
    IR_VALUE_PARAMETER,
    IR_VALUE_INSTRUCTION
} IRValueKind;

struct IRValue {
    size_t id;

    IRType* type;
    IRValueKind kind;
};

/* =====================================================
   Instructions
   ===================================================== */

typedef enum {
    IR_OP_CONSTANT,

    IR_OP_ADD,
    IR_OP_SUB,
    IR_OP_MUL,
    IR_OP_DIV,
    IR_OP_MOD,

    IR_OP_NEGATE,

    IR_OP_EQUAL,
    IR_OP_NOT_EQUAL,
    IR_OP_LESS,
    IR_OP_LESS_EQUAL,
    IR_OP_GREATER,
    IR_OP_GREATER_EQUAL,

    IR_OP_LOGICAL_AND,
    IR_OP_LOGICAL_OR,
    IR_OP_LOGICAL_NOT,

    IR_OP_BIT_AND,
    IR_OP_BIT_OR,

    IR_OP_CALL,

    IR_OP_ALLOCA,
    IR_OP_LOAD,
    IR_OP_STORE,

    IR_OP_GET_ELEMENT_PTR,

    IR_OP_CAST,

    IR_OP_PHI
} IROpcode;

typedef struct IRPhiIncoming {
    IRValue* value;
    IRBasicBlock* block;

    struct IRPhiIncoming* next;
} IRPhiIncoming;

typedef enum {
    IR_GEP_DEFAULT,
    IR_GEP_POINTER_INDEX
} IRGEPMode;

typedef enum {
    IR_CONSTANT_NONE,
    IR_CONSTANT_SIGNED_INTEGER,
    IR_CONSTANT_UNSIGNED_INTEGER,
    IR_CONSTANT_FLOAT,
    IR_CONSTANT_BOOL,
    IR_CONSTANT_CHAR,
    IR_CONSTANT_STRING
} IRConstantKind;

typedef union {
    int64_t signed_integer;
    uint64_t unsigned_integer;
    double floating_point;
    bool boolean;
    char character;
    const char* string_value;
} IRConstantValue;

struct IRInstruction {
    IROpcode opcode;

    /*
     * Target function for IR_OP_CALL.
     * NULL for all other opcodes.
     */
    IRFunction* callee;

    IRValue* result;

    IRConstantKind constant_kind;
    IRConstantValue constant_value;
    bool has_constant_value;

    IRValue** operands;
    size_t operand_count;

    IRGEPMode gep_mode;

    /*
     * Static aggregate field index for IR_OP_GET_ELEMENT_PTR
     * when accessing a STRUCT field.
     */
    size_t field_index;

    IRPhiIncoming* phi_incoming;

    IRLocation location;

    IRInstruction* next;
};

/* =====================================================
   Control flow terminators
   ===================================================== */

typedef enum {
    IR_TERM_BRANCH,
    IR_TERM_CONDITIONAL_BRANCH,
    IR_TERM_RETURN,
    IR_TERM_UNREACHABLE
} IRTerminatorKind;

struct IRTerminator {
    IRTerminatorKind kind;

    IRValue* condition;
    IRValue* return_value;

    IRBasicBlock* target;
    IRBasicBlock* true_target;
    IRBasicBlock* false_target;

    IRLocation location;
};

/* =====================================================
   Basic blocks
   ===================================================== */

struct IRBasicBlock {
    size_t id;

    char* name;

    IRInstruction* first_instruction;
    IRInstruction* last_instruction;

    IRTerminator* terminator;

    IRBasicBlock* next;
};

/* =====================================================
   Functions
   ===================================================== */

typedef enum {
    IR_CALLING_CONVENTION_NATIVE,
    IR_CALLING_CONVENTION_C
} IRCallingConvention;

typedef struct IRParameter {
    char* name;
    IRValue* value;

    struct IRParameter* next;
} IRParameter;

struct IRFunction {
    char* name;

    IRType* return_type;

    IRParameter* parameters;
    size_t parameter_count;

    IRBasicBlock* first_block;
    IRBasicBlock* last_block;

    size_t next_value_id;
    size_t next_block_id;

    bool is_external;

    IRCallingConvention calling_convention;

    IRFunction* next;
};

/* =====================================================
   Module
   ===================================================== */

struct IRModule {
    char* name;

    IRType* types;
    IRFunction* functions;

    IRFunction* last_function;
};

/* =====================================================
   Module lifecycle
   ===================================================== */

IRModule* ir_module_new(const char* name);
void ir_module_free(IRModule* module);

/* =====================================================
   Type construction
   ===================================================== */

IRType* ir_type_get_primitive(
    IRModule* module,
    IRTypeKind kind
);

IRType* ir_type_new_pointer(
    IRModule* module,
    IRType* element_type
);

IRType* ir_type_new_array(
    IRModule* module,
    IRType* element_type,
    size_t array_size
);

IRType* ir_type_new_struct(
    IRModule* module,
    const char* name
);

IRType* ir_type_new_enum(
    IRModule* module,
    const char* name
);

bool ir_type_add_field(
    IRType* type,
    const char* name,
    IRType* field_type
);

bool ir_type_add_variant(
    IRType* type,
    const char* name,
    IRType** payload_types,
    size_t payload_count
);

/* =====================================================
   Function construction
   ===================================================== */

IRFunction* ir_function_new(
    IRModule* module,
    const char* name,
    IRType* return_type,
    bool is_external
);

IRValue* ir_function_add_parameter(
    IRFunction* function,
    const char* name,
    IRType* type
);

/* =====================================================
   Basic block construction
   ===================================================== */

IRBasicBlock* ir_block_new(
    IRFunction* function,
    const char* name
);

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
);

bool ir_instruction_set_signed_constant(
    IRInstruction* instruction,
    int64_t value
);

bool ir_instruction_set_unsigned_constant(
    IRInstruction* instruction,
    uint64_t value
);

bool ir_instruction_set_float_constant(
    IRInstruction* instruction,
    double value
);

bool ir_instruction_set_bool_constant(
    IRInstruction* instruction,
    bool value
);

bool ir_instruction_set_char_constant(
    IRInstruction* instruction,
    char value
);

bool ir_instruction_set_string_constant(
    IRInstruction* instruction,
    const char* value
);

bool ir_instruction_set_callee(
    IRInstruction* instruction,
    IRFunction* callee
);

bool ir_block_append_instruction(
    IRBasicBlock* block,
    IRInstruction* instruction
);

/* =====================================================
   Phi instructions
   ===================================================== */

bool ir_phi_add_incoming(
    IRInstruction* instruction,
    IRValue* value,
    IRBasicBlock* block
);

/* =====================================================
   Terminators
   ===================================================== */

bool ir_block_set_branch(
    IRBasicBlock* block,
    IRBasicBlock* target
);

bool ir_block_set_conditional_branch(
    IRBasicBlock* block,
    IRValue* condition,
    IRBasicBlock* true_target,
    IRBasicBlock* false_target
);

bool ir_block_set_return(
    IRBasicBlock* block,
    IRValue* value
);

bool ir_block_set_unreachable(
    IRBasicBlock* block
);

/* =====================================================
   Verification
   ===================================================== */

bool ir_verify_module(
    const IRModule* module,
    FILE* output
);

#endif
