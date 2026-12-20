#include "backend_llvm.h"

#include <llvm-c/Core.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/Analysis.h>

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>

typedef struct LLVMTypeEntry {
    const IRType* source;
    LLVMTypeRef target;
    struct LLVMTypeEntry* next;
} LLVMTypeEntry;

typedef struct LLVMFunctionState {
    const IRFunction* source;
    LLVMValueRef function;
    LLVMValueRef* values;
    LLVMBasicBlockRef* blocks;
    struct LLVMFunctionState* next;
} LLVMFunctionState;

typedef struct {
    LLVMContextRef context;
    LLVMModuleRef module;
    LLVMBuilderRef builder;

    LLVMTypeEntry* types;
    LLVMFunctionState* functions;

    FILE* diagnostics;
    bool failed;
} LLVMBackendState;

static void llvm_backend_error(
    LLVMBackendState* state,
    const char* message
) {
    if (!state) {
        return;
    }

    state->failed = true;

    if (state->diagnostics) {
        fprintf(
            state->diagnostics,
            "[LLVM BACKEND ERROR] %s\n",
            message
        );
    }
}

bool backend_llvm_init(void) {
    if (LLVMInitializeNativeTarget()) {
        return false;
    }

    if (LLVMInitializeNativeAsmPrinter()) {
        return false;
    }

    if (LLVMInitializeNativeAsmParser()) {
        return false;
    }

    return true;
}

static LLVMTypeRef llvm_backend_get_type(
    LLVMBackendState* state,
    const IRType* type
);

static LLVMTypeEntry* llvm_backend_find_type(
    LLVMBackendState* state,
    const IRType* type
) {
    for (
        LLVMTypeEntry* entry = state->types;
        entry;
        entry = entry->next
    ) {
        if (entry->source == type) {
            return entry;
        }
    }

    return NULL;
}

static bool llvm_backend_register_type(
    LLVMBackendState* state,
    const IRType* source,
    LLVMTypeRef target
) {
    LLVMTypeEntry* entry = calloc(1, sizeof(LLVMTypeEntry));

    if (!entry) {
        return false;
    }

    entry->source = source;
    entry->target = target;
    entry->next = state->types;
    state->types = entry;

    return true;
}

static LLVMTypeRef llvm_backend_get_type(
    LLVMBackendState* state,
    const IRType* type
) {
    if (!state || !type) {
        return NULL;
    }

    LLVMTypeEntry* cached = llvm_backend_find_type(
        state,
        type
    );

    if (cached) {
        return cached->target;
    }

    LLVMTypeRef result = NULL;

    switch (type->kind) {
        case IR_TYPE_VOID:
            result = LLVMVoidTypeInContext(state->context);
            break;

        case IR_TYPE_BOOL:
            result = LLVMInt1TypeInContext(state->context);
            break;

        case IR_TYPE_CHAR:
        case IR_TYPE_I8:
        case IR_TYPE_U8:
            result = LLVMInt8TypeInContext(state->context);
            break;

        case IR_TYPE_STRING:
            result = LLVMPointerTypeInContext(state->context, 0);
            break;

        case IR_TYPE_ENUM:
            result = LLVMInt32TypeInContext(state->context);
            break;

        case IR_TYPE_I16:
        case IR_TYPE_U16:
            result = LLVMInt16TypeInContext(state->context);
            break;

        case IR_TYPE_I32:
        case IR_TYPE_U32:
            result = LLVMInt32TypeInContext(state->context);
            break;

        case IR_TYPE_I64:
        case IR_TYPE_U64:
            result = LLVMInt64TypeInContext(state->context);
            break;

        case IR_TYPE_F32:
            result = LLVMFloatTypeInContext(state->context);
            break;

        case IR_TYPE_F64:
            result = LLVMDoubleTypeInContext(state->context);
            break;

        case IR_TYPE_POINTER: {
            if (!type->element_type) {
                return NULL;
            }

            if (!llvm_backend_get_type(
                    state,
                    type->element_type
                )) {
                return NULL;
            }

            result = LLVMPointerTypeInContext(
                state->context,
                0
            );

            break;
        }

        case IR_TYPE_ARRAY: {
            LLVMTypeRef element_type = llvm_backend_get_type(
                state,
                type->element_type
            );

            if (!element_type) {
                return NULL;
            }

            if (type->array_size > UINT_MAX) {
                return NULL;
            }

            result = LLVMArrayType(
                element_type,
                (unsigned)type->array_size
            );

            break;
        }

        case IR_TYPE_STRUCT: {
            if (!type->name) {
                return NULL;
            }

            result = LLVMStructCreateNamed(
                state->context,
                type->name
            );

            if (!result ||
                !llvm_backend_register_type(
                    state,
                    type,
                    result
                )) {
                return NULL;
            }

            size_t count = 0;

            for (
                const IRTypeField* field = type->fields;
                field;
                field = field->next
            ) {
                count++;
            }

            LLVMTypeRef* fields = NULL;

            if (count > 0) {
                fields = calloc(count, sizeof(LLVMTypeRef));

                if (!fields) {
                    return NULL;
                }
            }

            size_t index = 0;

            for (
                const IRTypeField* field = type->fields;
                field;
                field = field->next
            ) {
                fields[index] = llvm_backend_get_type(
                    state,
                    field->type
                );

                if (!fields[index]) {
                    free(fields);
                    return NULL;
                }

                index++;
            }

            LLVMStructSetBody(
                result,
                fields,
                (unsigned)count,
                false
            );

            free(fields);
            return result;
        }

        case IR_TYPE_ANY:
        default:
            return NULL;
    }

    if (!result ||
        !llvm_backend_register_type(
            state,
            type,
            result
        )) {
        return NULL;
    }

    return result;
}

static LLVMFunctionState* llvm_backend_find_function(
    LLVMBackendState* state,
    const IRFunction* function
) {
    for (
        LLVMFunctionState* entry = state->functions;
        entry;
        entry = entry->next
    ) {
        if (entry->source == function) {
            return entry;
        }
    }

    return NULL;
}

static LLVMValueRef llvm_backend_get_value(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRValue* value
) {
    if (!state || !function || !value ||
        value->id >= function->source->next_value_id) {
        return NULL;
    }

    return function->values[value->id];
}

static LLVMBasicBlockRef llvm_backend_get_block(
    LLVMFunctionState* function,
    const IRBasicBlock* block
) {
    if (!function || !block ||
        block->id >= function->source->next_block_id) {
        return NULL;
    }

    return function->blocks[block->id];
}

static bool llvm_backend_declare_functions(
    LLVMBackendState* state,
    const IRModule* module
) {
    for (
        const IRFunction* function = module->functions;
        function;
        function = function->next
    ) {
        LLVMTypeRef return_type = llvm_backend_get_type(
            state,
            function->return_type
        );

        if (!return_type) {
            llvm_backend_error(
                state,
                "Unsupported function return type"
            );
            return false;
        }

        LLVMTypeRef* parameter_types = NULL;

        if (function->parameter_count > 0) {
            parameter_types = calloc(
                function->parameter_count,
                sizeof(LLVMTypeRef)
            );

            if (!parameter_types) {
                llvm_backend_error(
                    state,
                    "Out of memory while declaring function"
                );
                return false;
            }
        }

        size_t index = 0;

        for (
            const IRParameter* parameter = function->parameters;
            parameter;
            parameter = parameter->next
        ) {
            parameter_types[index] = llvm_backend_get_type(
                state,
                parameter->value->type
            );

            if (!parameter_types[index]) {
                free(parameter_types);
                llvm_backend_error(
                    state,
                    "Unsupported function parameter type"
                );
                return false;
            }

            index++;
        }

        LLVMTypeRef function_type = LLVMFunctionType(
            return_type,
            parameter_types,
            (unsigned)function->parameter_count,
            false
        );

        free(parameter_types);

        LLVMValueRef llvm_function = LLVMAddFunction(
            state->module,
            function->name,
            function_type
        );

        if (!llvm_function) {
            llvm_backend_error(
                state,
                "Could not declare LLVM function"
            );
            return false;
        }

        if (function->calling_convention ==
            IR_CALLING_CONVENTION_C) {

            LLVMSetFunctionCallConv(
                llvm_function,
                LLVMCCallConv
            );
        }

        LLVMFunctionState* entry = calloc(
            1,
            sizeof(LLVMFunctionState)
        );

        if (!entry) {
            return false;
        }

        entry->source = function;
        entry->function = llvm_function;

        if (function->next_value_id > 0) {
            entry->values = calloc(
                function->next_value_id,
                sizeof(LLVMValueRef)
            );

            if (!entry->values) {
                free(entry);
                return false;
            }
        }

        if (function->next_block_id > 0) {
            entry->blocks = calloc(
                function->next_block_id,
                sizeof(LLVMBasicBlockRef)
            );

            if (!entry->blocks) {
                free(entry->values);
                free(entry);
                return false;
            }
        }

        entry->next = state->functions;
        state->functions = entry;

        unsigned parameter_index = 0;

        for (
            const IRParameter* parameter = function->parameters;
            parameter;
            parameter = parameter->next
        ) {
            LLVMValueRef value = LLVMGetParam(
                llvm_function,
                parameter_index++
            );

            LLVMSetValueName2(
                value,
                parameter->name,
                strlen(parameter->name)
            );

            entry->values[parameter->value->id] = value;
        }

        for (
            const IRBasicBlock* block = function->first_block;
            block;
            block = block->next
        ) {
            entry->blocks[block->id] = LLVMAppendBasicBlockInContext(
                state->context,
                llvm_function,
                block->name
            );
        }
    }

    return true;
}

static bool llvm_backend_emit_constant(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {
    LLVMTypeRef type = llvm_backend_get_type(
        state,
        instruction->result->type
    );

    if (!type || !instruction->has_constant_value) {
        return false;
    }

    LLVMValueRef value = NULL;

    switch (instruction->constant_kind) {
        case IR_CONSTANT_SIGNED_INTEGER:
            value = LLVMConstInt(
                type,
                (unsigned long long)
                    instruction->constant_value.signed_integer,
                true
            );
            break;

        case IR_CONSTANT_UNSIGNED_INTEGER:
            value = LLVMConstInt(
                type,
                instruction->constant_value.unsigned_integer,
                false
            );
            break;

        case IR_CONSTANT_BOOL:
            value = LLVMConstInt(
                type,
                instruction->constant_value.boolean ? 1 : 0,
                false
            );
            break;

        case IR_CONSTANT_CHAR:
            value = LLVMConstInt(
                type,
                (unsigned char)
                    instruction->constant_value.character,
                false
            );
            break;

        case IR_CONSTANT_FLOAT:
            value = LLVMConstReal(
                type,
                instruction->constant_value.floating_point
            );
            break;

        case IR_CONSTANT_STRING:
            value = LLVMBuildGlobalStringPtr(
                state->builder,
                instruction->constant_value.string_value
                    ? instruction->constant_value.string_value
                    : "",
                "str"
            );
            break;

        default:
            return false;
    }

    function->values[instruction->result->id] = value;
    return true;
}

static bool llvm_backend_emit_call(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {
    LLVMFunctionState* callee = llvm_backend_find_function(
        state,
        instruction->callee
    );

    if (!callee || instruction->operand_count > UINT_MAX) {
        llvm_backend_error(
            state,
            "Invalid function call target or argument count"
        );
        return false;
    }

    LLVMValueRef* arguments = NULL;

    if (instruction->operand_count > 0) {
        arguments = calloc(
            instruction->operand_count,
            sizeof(LLVMValueRef)
        );

        if (!arguments) {
            llvm_backend_error(
                state,
                "Out of memory while preparing function call"
            );
            return false;
        }
    }

    for (size_t i = 0; i < instruction->operand_count; i++) {
        arguments[i] = llvm_backend_get_value(
            state,
            function,
            instruction->operands[i]
        );

        if (!arguments[i]) {
            free(arguments);

            llvm_backend_error(
                state,
                "Invalid function call argument"
            );
            return false;
        }
    }

    LLVMTypeRef function_type = LLVMGlobalGetValueType(
        callee->function
    );

    if (!function_type) {
        free(arguments);
        return false;
    }

    LLVMValueRef result = LLVMBuildCall2(
        state->builder,
        function_type,
        callee->function,
        arguments,
        (unsigned)instruction->operand_count,
        instruction->result ? "call" : ""
    );

    if (callee->source->calling_convention ==
        IR_CALLING_CONVENTION_C) {

        LLVMSetInstructionCallConv(
            result,
            LLVMCCallConv
        );
    }

    free(arguments);

    if (!result) {
        return false;
    }

    if (instruction->result) {
        function->values[instruction->result->id] = result;
    }

    return true;
}

static bool llvm_backend_emit_memory_instruction(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {
    LLVMValueRef result = NULL;

    switch (instruction->opcode) {
        case IR_OP_ALLOCA: {
            if (!instruction->result ||
                instruction->result->type->kind != IR_TYPE_POINTER ||
                !instruction->result->type->element_type) {
                llvm_backend_error(
                    state,
                    "Invalid ALLOCA instruction"
                );
                return false;
            }

            LLVMTypeRef allocated_type = llvm_backend_get_type(
                state,
                instruction->result->type->element_type
            );

            if (!allocated_type) {
                llvm_backend_error(
                    state,
                    "Unsupported ALLOCA element type"
                );
                return false;
            }

            result = LLVMBuildAlloca(
                state->builder,
                allocated_type,
                "alloca"
            );

            break;
        }

        case IR_OP_LOAD: {
            if (!instruction->result ||
                instruction->operand_count != 1) {
                llvm_backend_error(
                    state,
                    "Invalid LOAD instruction"
                );
                return false;
            }

            LLVMValueRef address = llvm_backend_get_value(
                state,
                function,
                instruction->operands[0]
            );

            LLVMTypeRef loaded_type = llvm_backend_get_type(
                state,
                instruction->result->type
            );

            if (!address || !loaded_type) {
                llvm_backend_error(
                    state,
                    "Invalid LOAD address or result type"
                );
                return false;
            }

            result = LLVMBuildLoad2(
                state->builder,
                loaded_type,
                address,
                "load"
            );

            break;
        }

        case IR_OP_STORE: {
            if (instruction->result ||
                instruction->operand_count != 2) {
                llvm_backend_error(
                    state,
                    "Invalid STORE instruction"
                );
                return false;
            }

            LLVMValueRef address = llvm_backend_get_value(
                state,
                function,
                instruction->operands[0]
            );

            LLVMValueRef value = llvm_backend_get_value(
                state,
                function,
                instruction->operands[1]
            );

            if (!address || !value) {
                llvm_backend_error(
                    state,
                    "Invalid STORE address or value"
                );
                return false;
            }

            result = LLVMBuildStore(
                state->builder,
                value,
                address
            );

            return result != NULL;
        }

        default:
            return false;
    }

    if (!result || !instruction->result) {
        return false;
    }

    function->values[instruction->result->id] = result;

    return true;
}

static bool llvm_backend_is_integer_type(const IRType* type) {
    if (!type) {
        return false;
    }

    return type->kind >= IR_TYPE_I8 &&
           type->kind <= IR_TYPE_U64;
}

static bool llvm_backend_emit_gep(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {
    if (!instruction->result ||
        instruction->result->type->kind != IR_TYPE_POINTER ||
        !instruction->result->type->element_type ||
        instruction->operand_count < 1) {
        llvm_backend_error(
            state,
            "Invalid GET_ELEMENT_PTR instruction"
        );
        return false;
    }

    const IRValue* base_value = instruction->operands[0];

    if (!base_value ||
        !base_value->type ||
        base_value->type->kind != IR_TYPE_POINTER ||
        !base_value->type->element_type) {
        llvm_backend_error(
            state,
            "Invalid GET_ELEMENT_PTR base pointer"
        );
        return false;
    }

    LLVMValueRef address = llvm_backend_get_value(
        state,
        function,
        base_value
    );

    const IRType* aggregate_type =
        base_value->type->element_type;

    LLVMTypeRef llvm_aggregate_type = llvm_backend_get_type(
        state,
        aggregate_type
    );

    if (!address || !llvm_aggregate_type) {
        llvm_backend_error(
            state,
            "Failed to resolve GET_ELEMENT_PTR base"
        );
        return false;
    }

    LLVMValueRef result = NULL;

    if (instruction->gep_mode ==
        IR_GEP_POINTER_INDEX) {

        if (instruction->operand_count != 2 ||
            !instruction->operands[1] ||
            !llvm_backend_is_integer_type(
                instruction->operands[1]->type
            ) ||
            aggregate_type !=
                instruction->result->type->element_type) {

            llvm_backend_error(
                state,
                "Invalid pointer indexing operands"
            );

            return false;
        }

        LLVMValueRef index = llvm_backend_get_value(
            state,
            function,
            instruction->operands[1]
        );

        if (!index) {
            llvm_backend_error(
                state,
                "Invalid pointer indexing value"
            );

            return false;
        }

        result = LLVMBuildGEP2(
            state->builder,
            llvm_aggregate_type,
            address,
            &index,
            1,
            "pointer.gep"
        );

    } else {

    switch (aggregate_type->kind) {
        case IR_TYPE_ARRAY: {
            if (instruction->operand_count != 2 ||
                !instruction->operands[1] ||
                !llvm_backend_is_integer_type(
                    instruction->operands[1]->type
                )) {
                llvm_backend_error(
                    state,
                    "Invalid array GET_ELEMENT_PTR operands"
                );
                return false;
            }

            LLVMValueRef index = llvm_backend_get_value(
                state,
                function,
                instruction->operands[1]
            );

            if (!index) {
                llvm_backend_error(
                    state,
                    "Invalid array GET_ELEMENT_PTR index"
                );
                return false;
            }

            LLVMValueRef indices[2] = {
                LLVMConstInt(
                    LLVMInt32TypeInContext(state->context),
                    0,
                    false
                ),
                index
            };

            result = LLVMBuildGEP2(
                state->builder,
                llvm_aggregate_type,
                address,
                indices,
                2,
                "array.gep"
            );

            break;
        }

        case IR_TYPE_I8:
        case IR_TYPE_I16:
        case IR_TYPE_I32:
        case IR_TYPE_I64:
        case IR_TYPE_U8:
        case IR_TYPE_U16:
        case IR_TYPE_U32:
        case IR_TYPE_U64:
        case IR_TYPE_BOOL:
        case IR_TYPE_F32:
        case IR_TYPE_F64:
        case IR_TYPE_POINTER: {
            if (instruction->operand_count != 2 ||
                !instruction->operands[1] ||
                !llvm_backend_is_integer_type(
                    instruction->operands[1]->type
                ) ||
                aggregate_type !=
                    instruction->result->type->element_type) {
                llvm_backend_error(
                    state,
                    "Invalid pointer GET_ELEMENT_PTR operands"
                );
                return false;
            }

            LLVMValueRef index = llvm_backend_get_value(
                state,
                function,
                instruction->operands[1]
            );

            if (!index) {
                llvm_backend_error(
                    state,
                    "Invalid pointer GET_ELEMENT_PTR index"
                );
                return false;
            }

            result = LLVMBuildGEP2(
                state->builder,
                llvm_aggregate_type,
                address,
                &index,
                1,
                "pointer.gep"
            );

            break;
        }

        case IR_TYPE_STRUCT: {

            /*
             * Pointer indexing:
             * ptr[i] -> pointer to struct element
             */
            if (instruction->operand_count == 2) {

                if (!instruction->operands[1] ||
                    !llvm_backend_is_integer_type(
                        instruction->operands[1]->type
                    ) ||
                    aggregate_type !=
                        instruction->result->type->element_type) {

                    llvm_backend_error(
                        state,
                        "Invalid struct pointer indexing operands"
                    );

                    return false;
                }

                LLVMValueRef index = llvm_backend_get_value(
                    state,
                    function,
                    instruction->operands[1]
                );

                if (!index) {
                    llvm_backend_error(
                        state,
                        "Invalid struct pointer index"
                    );

                    return false;
                }

                result = LLVMBuildGEP2(
                    state->builder,
                    llvm_aggregate_type,
                    address,
                    &index,
                    1,
                    "struct.pointer.gep"
                );

                break;
            }

            /*
             * Struct field access:
             * object.field
             */
            if (instruction->operand_count == 1 &&
                instruction->field_index <= UINT_MAX) {

                result = LLVMBuildStructGEP2(
                    state->builder,
                    llvm_aggregate_type,
                    address,
                    (unsigned)instruction->field_index,
                    "struct.gep"
                );

                break;
            }

            llvm_backend_error(
                state,
                "Invalid struct GET_ELEMENT_PTR operands"
            );

            return false;
        }

        default:
            llvm_backend_error(
                state,
                "Unsupported GET_ELEMENT_PTR aggregate type"
            );
            return false;
    }

    }

    if (!result) {
        llvm_backend_error(
            state,
            "Failed to generate GET_ELEMENT_PTR"
        );
        return false;
    }

    function->values[instruction->result->id] = result;

    return true;
}

static bool llvm_backend_is_signed_integer_type(
    const IRType* type
) {
    if (!type) {
        return false;
    }

    return type->kind == IR_TYPE_I8 ||
           type->kind == IR_TYPE_I16 ||
           type->kind == IR_TYPE_I32 ||
           type->kind == IR_TYPE_I64;
}

static bool llvm_backend_emit_cast(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {
    if (!state ||
        !function ||
        !instruction ||
        instruction->operand_count != 1 ||
        !instruction->operands[0] ||
        !instruction->result) {
        return false;
    }

    const IRType* source_type =
        instruction->operands[0]->type;

    const IRType* target_type =
        instruction->result->type;

    LLVMValueRef source = llvm_backend_get_value(
        state,
        function,
        instruction->operands[0]
    );

    if (!source || !source_type || !target_type) {
        return false;
    }

    LLVMValueRef result = NULL;

    bool source_float =
        source_type->kind == IR_TYPE_F32 ||
        source_type->kind == IR_TYPE_F64;

    bool target_float =
        target_type->kind == IR_TYPE_F32 ||
        target_type->kind == IR_TYPE_F64;

    bool source_signed =
        llvm_backend_is_signed_integer_type(source_type);

    bool target_signed =
        llvm_backend_is_signed_integer_type(target_type);

    if (source_float && target_float) {
        if (source_type->kind == target_type->kind) {
            result = source;
        } else if (target_type->kind == IR_TYPE_F64) {
            result = LLVMBuildFPExt(
                state->builder,
                source,
                llvm_backend_get_type(state, target_type),
                "cast.fpext"
            );
        } else {
            result = LLVMBuildFPTrunc(
                state->builder,
                source,
                llvm_backend_get_type(state, target_type),
                "cast.fptrunc"
            );
        }
    } else if (source_float && !target_float) {
        LLVMTypeRef target = llvm_backend_get_type(
            state,
            target_type
        );

        result = target_signed
            ? LLVMBuildFPToSI(
                state->builder,
                source,
                target,
                "cast.fptosi"
            )
            : LLVMBuildFPToUI(
                state->builder,
                source,
                target,
                "cast.fptoui"
            );
    } else if (!source_float && target_float) {
        LLVMTypeRef target = llvm_backend_get_type(
            state,
            target_type
        );

        result = source_signed
            ? LLVMBuildSIToFP(
                state->builder,
                source,
                target,
                "cast.sitofp"
            )
            : LLVMBuildUIToFP(
                state->builder,
                source,
                target,
                "cast.uitofp"
            );
    } else if ((source_type->kind == IR_TYPE_STRING ||
                source_type->kind == IR_TYPE_POINTER) &&
               (target_type->kind == IR_TYPE_POINTER ||
                target_type->kind == IR_TYPE_STRING)) {

        LLVMTypeRef target = llvm_backend_get_type(
            state,
            target_type
        );

        if (!target) {
            return false;
        }

        result = LLVMBuildBitCast(
            state->builder,
            source,
            target,
            "cast.strptr"
        );

    } else if (llvm_backend_is_integer_type(source_type) &&
               target_type->kind == IR_TYPE_POINTER) {
        LLVMTypeRef target = llvm_backend_get_type(
            state,
            target_type
        );

        if (!target) {
            return false;
        }

        result = LLVMBuildIntToPtr(
            state->builder,
            source,
            target,
            "cast.inttoptr"
        );

    } else {
        unsigned source_width = LLVMGetIntTypeWidth(
            LLVMTypeOf(source)
        );

        LLVMTypeRef target = llvm_backend_get_type(
            state,
            target_type
        );

        unsigned target_width = target
            ? LLVMGetIntTypeWidth(target)
            : 0;

        if (!target_width) {
            return false;
        }

        if (source_width == target_width) {
            result = source;
        } else if (source_width > target_width) {
            result = LLVMBuildTrunc(
                state->builder,
                source,
                target,
                "cast.trunc"
            );
        } else {
            result = source_signed
                ? LLVMBuildSExt(
                    state->builder,
                    source,
                    target,
                    "cast.sext"
                )
                : LLVMBuildZExt(
                    state->builder,
                    source,
                    target,
                    "cast.zext"
                );
        }
    }

    if (!result) {
        llvm_backend_error(
            state,
            "Failed to generate CAST instruction"
        );
        return false;
    }

    function->values[instruction->result->id] = result;

    return true;
}

static bool llvm_backend_emit_instruction(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRInstruction* instruction
) {

    if (instruction->opcode == IR_OP_PHI) {
        return true;
    }

    if (instruction->opcode == IR_OP_CONSTANT) {
        return llvm_backend_emit_constant(
            state,
            function,
            instruction
        );
    }

    if (instruction->opcode == IR_OP_CALL) {
        return llvm_backend_emit_call(
            state,
            function,
            instruction
        );
    }

    if (instruction->opcode == IR_OP_ALLOCA ||
        instruction->opcode == IR_OP_LOAD ||
        instruction->opcode == IR_OP_STORE) {
        return llvm_backend_emit_memory_instruction(
            state,
            function,
            instruction
        );
    }

    if (instruction->opcode == IR_OP_GET_ELEMENT_PTR) {
        return llvm_backend_emit_gep(
            state,
            function,
            instruction
        );
    }

    if (instruction->opcode == IR_OP_CAST) {
        return llvm_backend_emit_cast(
            state,
            function,
            instruction
        );
    }

    LLVMValueRef operands[3] = {0};

    for (size_t i = 0; i < instruction->operand_count; i++) {
        if (i >= 3) {
            return false;
        }

        operands[i] = llvm_backend_get_value(
            state,
            function,
            instruction->operands[i]
        );

        if (!operands[i]) {
            return false;
        }
    }

    LLVMValueRef result = NULL;

    switch (instruction->opcode) {
        case IR_OP_ADD:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFAdd(
                    state->builder,
                    operands[0],
                    operands[1],
                    "fadd"
                )
                : LLVMBuildAdd(
                    state->builder,
                    operands[0],
                    operands[1],
                    "add"
                );
            break;

        case IR_OP_SUB:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFSub(
                    state->builder,
                    operands[0],
                    operands[1],
                    "fsub"
                )
                : LLVMBuildSub(
                    state->builder,
                    operands[0],
                    operands[1],
                    "sub"
                );
            break;

        case IR_OP_MUL:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFMul(
                    state->builder,
                    operands[0],
                    operands[1],
                    "fmul"
                )
                : LLVMBuildMul(
                    state->builder,
                    operands[0],
                    operands[1],
                    "mul"
                );
            break;

        case IR_OP_DIV:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFDiv(
                    state->builder,
                    operands[0],
                    operands[1],
                    "fdiv"
                )
                : LLVMBuildSDiv(
                    state->builder,
                    operands[0],
                    operands[1],
                    "div"
                );
            break;

        case IR_OP_MOD:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFRem(
                    state->builder,
                    operands[0],
                    operands[1],
                    "frem"
                )
                : LLVMBuildSRem(
                    state->builder,
                    operands[0],
                    operands[1],
                    "mod"
                );
            break;

        case IR_OP_NEGATE:
            result = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMFloatTypeKind ||
            LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            ) == LLVMDoubleTypeKind
                ? LLVMBuildFNeg(
                    state->builder,
                    operands[0],
                    "fneg"
                )
                : LLVMBuildNeg(
                    state->builder,
                    operands[0],
                    "neg"
                );
            break;

        case IR_OP_EQUAL:
        case IR_OP_NOT_EQUAL:
        case IR_OP_LESS:
        case IR_OP_LESS_EQUAL:
        case IR_OP_GREATER:
        case IR_OP_GREATER_EQUAL: {
            LLVMTypeKind kind = LLVMGetTypeKind(
                LLVMTypeOf(operands[0])
            );

            LLVMIntPredicate predicate;

            switch (instruction->opcode) {
                case IR_OP_EQUAL:
                    predicate = LLVMIntEQ;
                    break;
                case IR_OP_NOT_EQUAL:
                    predicate = LLVMIntNE;
                    break;
                case IR_OP_LESS:
                    predicate = LLVMIntSLT;
                    break;
                case IR_OP_LESS_EQUAL:
                    predicate = LLVMIntSLE;
                    break;
                case IR_OP_GREATER:
                    predicate = LLVMIntSGT;
                    break;
                default:
                    predicate = LLVMIntSGE;
                    break;
            }

            if (kind == LLVMFloatTypeKind ||
                kind == LLVMDoubleTypeKind) {
                LLVMRealPredicate real_predicate;

                switch (instruction->opcode) {
                    case IR_OP_EQUAL:
                        real_predicate = LLVMRealOEQ;
                        break;
                    case IR_OP_NOT_EQUAL:
                        real_predicate = LLVMRealONE;
                        break;
                    case IR_OP_LESS:
                        real_predicate = LLVMRealOLT;
                        break;
                    case IR_OP_LESS_EQUAL:
                        real_predicate = LLVMRealOLE;
                        break;
                    case IR_OP_GREATER:
                        real_predicate = LLVMRealOGT;
                        break;
                    default:
                        real_predicate = LLVMRealOGE;
                        break;
                }

                result = LLVMBuildFCmp(
                    state->builder,
                    real_predicate,
                    operands[0],
                    operands[1],
                    "fcmp"
                );
            } else {
                result = LLVMBuildICmp(
                    state->builder,
                    predicate,
                    operands[0],
                    operands[1],
                    "icmp"
                );
            }

            break;
        }

        case IR_OP_LOGICAL_AND:
            result = LLVMBuildAnd(
                state->builder,
                operands[0],
                operands[1],
                "and"
            );
            break;

        case IR_OP_LOGICAL_OR:
            result = LLVMBuildOr(
                state->builder,
                operands[0],
                operands[1],
                "or"
            );
            break;

        case IR_OP_LOGICAL_NOT:
            result = LLVMBuildNot(
                state->builder,
                operands[0],
                "not"
            );
            break;

        case IR_OP_BIT_AND:
            result = LLVMBuildAnd(
                state->builder,
                operands[0],
                operands[1],
                "bitand"
            );
            break;

        case IR_OP_BIT_OR:
            result = LLVMBuildOr(
                state->builder,
                operands[0],
                operands[1],
                "bitor"
            );
            break;

        default:
            llvm_backend_error(
                state,
                "Instruction is not implemented in this backend stage"
            );
            return false;
    }

    if (!result || !instruction->result) {
        return false;
    }

    function->values[instruction->result->id] = result;
    return true;
}

static bool llvm_backend_emit_terminator(
    LLVMBackendState* state,
    LLVMFunctionState* function,
    const IRTerminator* terminator
) {
    if (!terminator) {
        return false;
    }

    switch (terminator->kind) {
        case IR_TERM_BRANCH: {
            LLVMBasicBlockRef target = llvm_backend_get_block(
                function,
                terminator->target
            );

            return target &&
                LLVMBuildBr(state->builder, target) != NULL;
        }

        case IR_TERM_CONDITIONAL_BRANCH: {
            LLVMValueRef condition = llvm_backend_get_value(
                state,
                function,
                terminator->condition
            );

            LLVMBasicBlockRef true_target =
                llvm_backend_get_block(
                    function,
                    terminator->true_target
                );

            LLVMBasicBlockRef false_target =
                llvm_backend_get_block(
                    function,
                    terminator->false_target
                );

            return condition &&
                true_target &&
                false_target &&
                LLVMBuildCondBr(
                    state->builder,
                    condition,
                    true_target,
                    false_target
                ) != NULL;
        }

        case IR_TERM_RETURN:
            if (terminator->return_value) {
                LLVMValueRef value = llvm_backend_get_value(
                    state,
                    function,
                    terminator->return_value
                );

                return value &&
                    LLVMBuildRet(state->builder, value) != NULL;
            }

            return LLVMBuildRetVoid(state->builder) != NULL;

        case IR_TERM_UNREACHABLE:
            return LLVMBuildUnreachable(state->builder) != NULL;

        default:
            return false;
    }
}

static bool llvm_backend_prepare_phi_nodes(
    LLVMBackendState* state,
    LLVMFunctionState* function
) {
    for (
        const IRBasicBlock* block = function->source->first_block;
        block;
        block = block->next
    ) {
        LLVMBasicBlockRef llvm_block =
            llvm_backend_get_block(function, block);

        if (!llvm_block) {
            return false;
        }

        LLVMPositionBuilderAtEnd(
            state->builder,
            llvm_block
        );

        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->opcode != IR_OP_PHI) {
                break;
            }

            if (!instruction->result ||
                !instruction->result->type) {
                llvm_backend_error(
                    state,
                    "Invalid PHI instruction"
                );
                return false;
            }

            LLVMTypeRef type = llvm_backend_get_type(
                state,
                instruction->result->type
            );

            if (!type) {
                llvm_backend_error(
                    state,
                    "Unsupported PHI result type"
                );
                return false;
            }

            LLVMValueRef phi = LLVMBuildPhi(
                state->builder,
                type,
                "phi"
            );

            if (!phi) {
                llvm_backend_error(
                    state,
                    "Failed to create PHI instruction"
                );
                return false;
            }

            function->values[instruction->result->id] = phi;
        }
    }

    return true;
}

static bool llvm_backend_complete_phi_nodes(
    LLVMBackendState* state,
    LLVMFunctionState* function
) {
    for (
        const IRBasicBlock* block = function->source->first_block;
        block;
        block = block->next
    ) {
        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (instruction->opcode != IR_OP_PHI) {
                break;
            }

            LLVMValueRef phi = llvm_backend_get_value(
                state,
                function,
                instruction->result
            );

            size_t incoming_count = 0;

            for (
                const IRPhiIncoming* incoming = instruction->phi_incoming;
                incoming;
                incoming = incoming->next
            ) {
                incoming_count++;
            }

            if (!phi ||
                incoming_count == 0 ||
                incoming_count > UINT_MAX) {
                llvm_backend_error(
                    state,
                    "Invalid PHI incoming values"
                );
                return false;
            }

            LLVMValueRef* values = calloc(
                incoming_count,
                sizeof(LLVMValueRef)
            );

            LLVMBasicBlockRef* blocks = calloc(
                incoming_count,
                sizeof(LLVMBasicBlockRef)
            );

            if (!values || !blocks) {
                free(values);
                free(blocks);

                llvm_backend_error(
                    state,
                    "Out of memory while completing PHI"
                );
                return false;
            }

            size_t index = 0;
            bool valid = true;

            for (
                const IRPhiIncoming* incoming = instruction->phi_incoming;
                incoming;
                incoming = incoming->next
            ) {
                values[index] = llvm_backend_get_value(
                    state,
                    function,
                    incoming->value
                );

                blocks[index] = llvm_backend_get_block(
                    function,
                    incoming->block
                );

                if (!values[index] || !blocks[index]) {
                    valid = false;
                    break;
                }

                index++;
            }

            if (valid) {
                LLVMAddIncoming(
                    phi,
                    values,
                    blocks,
                    (unsigned)incoming_count
                );
            }

            free(values);
            free(blocks);

            if (!valid) {
                llvm_backend_error(
                    state,
                    "Could not resolve PHI incoming values"
                );
                return false;
            }
        }
    }

    return true;
}

static bool llvm_backend_emit_function_body(
    LLVMBackendState* state,
    LLVMFunctionState* function
) {
    if (function->source->is_external) {
        return true;
    }

    if (!llvm_backend_prepare_phi_nodes(
            state,
            function
        )) {
        return false;
    }

    for (
        const IRBasicBlock* block = function->source->first_block;
        block;
        block = block->next
    ) {
        LLVMBasicBlockRef llvm_block = llvm_backend_get_block(
            function,
            block
        );

        if (!llvm_block) {
            return false;
        }

        LLVMPositionBuilderAtEnd(
            state->builder,
            llvm_block
        );

        for (
            const IRInstruction* instruction = block->first_instruction;
            instruction;
            instruction = instruction->next
        ) {
            if (!llvm_backend_emit_instruction(
                    state,
                    function,
                    instruction
                )) {
                return false;
            }
        }

        if (!llvm_backend_emit_terminator(
                state,
                function,
                block->terminator
            )) {
            return false;
        }
    }

    return llvm_backend_complete_phi_nodes(
        state,
        function
    );
}

static void llvm_backend_state_free(
    LLVMBackendState* state
) {
    if (!state) {
        return;
    }

    LLVMFunctionState* function = state->functions;

    while (function) {
        LLVMFunctionState* next = function->next;

        free(function->values);
        free(function->blocks);
        free(function);

        function = next;
    }

    LLVMTypeEntry* type = state->types;

    while (type) {
        LLVMTypeEntry* next = type->next;
        free(type);
        type = next;
    }

    if (state->builder) {
        LLVMDisposeBuilder(state->builder);
    }

    if (state->module) {
        LLVMDisposeModule(state->module);
    }

    if (state->context) {
        LLVMContextDispose(state->context);
    }
}

static bool llvm_backend_emit_module(
    void* context,
    const IRModule* module,
    const BackendOptions* options,
    FILE* diagnostics
) {
    (void)context;

    if (!module || !options || !options->output_path) {
        return false;
    }

    if (!backend_llvm_init()) {
        if (diagnostics) {
            fprintf(
                diagnostics,
                "[LLVM BACKEND ERROR] Native target initialization failed\n"
            );
        }
        return false;
    }

    if (!ir_verify_module(module, diagnostics)) {
        return false;
    }

    LLVMBackendState state = {0};
    state.diagnostics = diagnostics;

    state.context = LLVMContextCreate();

    if (!state.context) {
        return false;
    }

    state.module = LLVMModuleCreateWithNameInContext(
        module->name ? module->name : "mixall",
        state.context
    );

    state.builder = LLVMCreateBuilderInContext(
        state.context
    );

    if (!state.module || !state.builder) {
        llvm_backend_state_free(&state);
        return false;
    }

    char* triple = NULL;

    if (options->target_triple) {
        size_t triple_length = strlen(options->target_triple);

        triple = malloc(triple_length + 1);

        if (triple) {
            memcpy(
                triple,
                options->target_triple,
                triple_length + 1
            );
        }
    } else {
        triple = LLVMGetDefaultTargetTriple();
    }

    if (!triple) {
        llvm_backend_state_free(&state);
        return false;
    }

    if (!triple) {
        llvm_backend_state_free(&state);
        return false;
    }

    LLVMSetTarget(state.module, triple);

    LLVMTargetRef target = NULL;
    char* target_error = NULL;

    if (LLVMGetTargetFromTriple(
            triple,
            &target,
            &target_error
        )) {
        if (diagnostics && target_error) {
            fprintf(
                diagnostics,
                "[LLVM TARGET ERROR] %s\n",
                target_error
            );
        }

        if (target_error) {
            LLVMDisposeMessage(target_error);
        }

        LLVMDisposeMessage(triple);
        llvm_backend_state_free(&state);
        return false;
    }

    LLVMCodeGenOptLevel optimization = LLVMCodeGenLevelNone;

    if (options->optimization_level == 1) {
        optimization = LLVMCodeGenLevelLess;
    } else if (options->optimization_level == 2) {
        optimization = LLVMCodeGenLevelDefault;
    } else if (options->optimization_level >= 3) {
        optimization = LLVMCodeGenLevelAggressive;
    }

    LLVMTargetMachineRef target_machine =
        LLVMCreateTargetMachine(
            target,
            triple,
            options->cpu ? options->cpu : "generic",
            "",
            optimization,
            LLVMRelocDefault,
            LLVMCodeModelDefault
        );

    if (!target_machine) {
        LLVMDisposeMessage(triple);
        llvm_backend_state_free(&state);
        return false;
    }

    LLVMTargetDataRef data_layout =
        LLVMCreateTargetDataLayout(target_machine);

    LLVMSetModuleDataLayout(
        state.module,
        data_layout
    );

    LLVMDisposeTargetData(data_layout);

    bool success = llvm_backend_declare_functions(
        &state,
        module
    );

    for (
        LLVMFunctionState* function = state.functions;
        success && function;
        function = function->next
    ) {
        success = llvm_backend_emit_function_body(
            &state,
            function
        );
    }

    if (success) {
        char* verification_message = NULL;

        if (LLVMVerifyModule(
                state.module,
                LLVMReturnStatusAction,
                &verification_message
            )) {
            success = false;

            if (diagnostics && verification_message) {
                fprintf(
                    diagnostics,
                    "[LLVM VERIFY ERROR]\n%s\n",
                    verification_message
                );
            }
        }

        if (verification_message) {
            LLVMDisposeMessage(verification_message);
        }
    }

    if (success) {
        char* output_error = NULL;

        LLVMCodeGenFileType file_type =
            options->output_kind == BACKEND_OUTPUT_ASSEMBLY
                ? LLVMAssemblyFile
                : LLVMObjectFile;

        success = !LLVMTargetMachineEmitToFile(
            target_machine,
            state.module,
            (char*)options->output_path,
            file_type,
            &output_error
        );

        if (!success && diagnostics && output_error) {
            fprintf(
                diagnostics,
                "[LLVM OUTPUT ERROR] %s\n",
                output_error
            );
        }

        if (output_error) {
            LLVMDisposeMessage(output_error);
        }
    }

    LLVMDisposeTargetMachine(target_machine);
    LLVMDisposeMessage(triple);

    llvm_backend_state_free(&state);

    return success;
}

static void llvm_backend_destroy(void* context) {
    free(context);
}

Backend* backend_llvm_new(void) {
    static const BackendVTable vtable = {
        .emit_module = llvm_backend_emit_module,
        .destroy = llvm_backend_destroy
    };

    BackendLLVMContext* context = calloc(
        1,
        sizeof(BackendLLVMContext)
    );

    if (!context) {
        return NULL;
    }

    context->initialized = backend_llvm_init();

    if (!context->initialized) {
        free(context);
        return NULL;
    }

    Backend* backend = backend_new(
        &vtable,
        context
    );

    if (!backend) {
        free(context);
        return NULL;
    }

    return backend;
}
