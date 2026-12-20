#include "ir_builder.h"

#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/*Helper to debug return false*/
#define IR_FAIL(msg) do { \
    fprintf(stderr, "[IR_BUILDER FAIL] %s:%d (%s): %s\n", __FILE__, __LINE__, __func__, (msg)); \
    return false; \
} while (0)

static void ir_builder_clear_locals(
    IRBuilder* builder
);

static IRInstruction* ir_builder_build_call(
    IRBuilder* builder,
    const AstExpr* expression
);

static void ir_builder_move_block_to_end(
    IRFunction* function,
    IRBasicBlock* block
) {
    if (!function || !block || function->last_block == block) {
        return;
    }

    IRBasicBlock* prev = NULL;
    IRBasicBlock* cur = function->first_block;
    while (cur && cur != block) {
        prev = cur;
        cur = cur->next;
    }

    if (!cur) {
        return;
    }

    if (prev) {
        prev->next = block->next;
    } else {
        function->first_block = block->next;
    }

    block->next = NULL;
    function->last_block->next = block;
    function->last_block = block;
}

/* =====================================================
   Lifecycle
   ===================================================== */

IRBuilder* ir_builder_new(
    IRModule* module,
    const SemanticModel* semantic_model,
    const AstProgram* program
) {
    if (!module || !semantic_model || !program) {
        return NULL;
    }

    if (semantic_model->program != program) {
        return NULL;
    }

    IRBuilder* builder = calloc(1, sizeof(IRBuilder));

    if (!builder) {
        return NULL;
    }

    builder->module = module;
    builder->semantic_model = semantic_model;
    builder->program = program;

    return builder;
}

void ir_builder_free(
    IRBuilder* builder
) {
    if (!builder) {
        return;
    }

    ir_builder_clear_locals(builder);

    free(builder);
}

/* =====================================================
   Local variable tracking
   ===================================================== */

static void ir_builder_clear_locals(
    IRBuilder* builder
) {
    if (!builder) {
        return;
    }

    IRBuilderLocal* local = builder->locals;

    while (local) {
        IRBuilderLocal* next = local->next;

        free(local);
        local = next;
    }

    builder->locals = NULL;
}

static IRBuilderLocal* ir_builder_find_local(
    IRBuilder* builder,
    const SemanticSymbol* symbol
) {
    if (!builder || !symbol) {
        return NULL;
    }

    for (
        IRBuilderLocal* local = builder->locals;
        local;
        local = local->next
    ) {
        if (local->symbol == symbol) {
            return local;
        }
    }

    return NULL;
}

static bool ir_builder_register_local(
    IRBuilder* builder,
    const SemanticSymbol* symbol,
    IRValue* address
) {
    if (!builder ||
        !symbol ||
        !address ||
        ir_builder_find_local(builder, symbol)) {
        return false;
    }

    IRBuilderLocal* local = calloc(
        1,
        sizeof(IRBuilderLocal)
    );

    if (!local) {
        return false;
    }

    local->symbol = symbol;
    local->address = address;

    local->next = builder->locals;
    builder->locals = local;

    return true;
}

/* =====================================================
   Primitive type conversion
   ===================================================== */

static IRTypeKind ir_builder_integer_kind(
    const SemanticType* type
) {
    if (type->is_signed) {
        switch (type->bit_width) {
            case 8:  return IR_TYPE_I8;
            case 16: return IR_TYPE_I16;
            case 32: return IR_TYPE_I32;
            case 64: return IR_TYPE_I64;
            default: return IR_TYPE_ANY;
        }
    }

    switch (type->bit_width) {
        case 8:  return IR_TYPE_U8;
        case 16: return IR_TYPE_U16;
        case 32: return IR_TYPE_U32;
        case 64: return IR_TYPE_U64;
        default: return IR_TYPE_ANY;
    }
}

static IRTypeKind ir_builder_float_kind(
    const SemanticType* type
) {
    switch (type->bit_width) {
        case 32: return IR_TYPE_F32;
        case 64: return IR_TYPE_F64;
        default: return IR_TYPE_ANY;
    }
}

/* =====================================================
   IR aggregate type lookup
   ===================================================== */

static IRType* ir_builder_find_aggregate_type(
    IRBuilder* builder,
    const char* name,
    IRTypeKind kind
) {
    if (!builder || !name) {
        return NULL;
    }

    for (IRType* type = builder->module->types;
         type;
         type = type->next) {

        if (type->kind == kind &&
            type->name &&
            strcmp(type->name, name) == 0) {
            return type;
        }
    }

    return NULL;
}

static IRType* ir_builder_get_or_create_aggregate_type(
    IRBuilder* builder,
    const char* name,
    IRTypeKind kind
) {
    IRType* type = ir_builder_find_aggregate_type(
        builder,
        name,
        kind
    );

    if (type) {
        return type;
    }

    if (kind == IR_TYPE_STRUCT) {
        return ir_type_new_struct(
            builder->module,
            name
        );
    }

    if (kind == IR_TYPE_ENUM) {
        return ir_type_new_enum(
            builder->module,
            name
        );
    }

    return NULL;
}

/* =====================================================
   Semantic type conversion
   ===================================================== */

IRType* ir_builder_get_type(
    IRBuilder* builder,
    const SemanticType* semantic_type
) {
    if (!builder || !semantic_type) {
        return NULL;
    }

    IRTypeKind kind;

    switch (semantic_type->kind) {
        case SEMANTIC_TYPE_VOID:
            kind = IR_TYPE_VOID;
            break;

        case SEMANTIC_TYPE_BOOL:
            kind = IR_TYPE_BOOL;
            break;

        case SEMANTIC_TYPE_CHAR:
            kind = IR_TYPE_CHAR;
            break;

        case SEMANTIC_TYPE_STRING:
            kind = IR_TYPE_STRING;
            break;

        case SEMANTIC_TYPE_INTEGER:
            kind = ir_builder_integer_kind(semantic_type);

            if (kind == IR_TYPE_ANY) {
                return NULL;
            }

            break;

        case SEMANTIC_TYPE_FLOAT:
            kind = ir_builder_float_kind(semantic_type);

            if (kind == IR_TYPE_ANY) {
                return NULL;
            }

            break;

        case SEMANTIC_TYPE_POINTER: {
            if (!semantic_type->element_type) {
                return NULL;
            }

            IRType* element_type = ir_builder_get_type(
                builder,
                semantic_type->element_type
            );

            if (!element_type) {
                return NULL;
            }

            return ir_type_new_pointer(
                builder->module,
                element_type
            );
        }

        case SEMANTIC_TYPE_ARRAY: {
            if (!semantic_type->element_type ||
                semantic_type->array_size == 0) {
                return NULL;
            }

            IRType* element_type = ir_builder_get_type(
                builder,
                semantic_type->element_type
            );

            if (!element_type) {
                return NULL;
            }

            return ir_type_new_array(
                builder->module,
                element_type,
                semantic_type->array_size
            );
        }

        case SEMANTIC_TYPE_STRUCT: {
            if (!semantic_type->name ||
                semantic_type->generic_count > 0) {
                return NULL;
            }

            return ir_builder_get_or_create_aggregate_type(
                builder,
                semantic_type->name,
                IR_TYPE_STRUCT
            );
        }

        case SEMANTIC_TYPE_ENUM: {
            if (!semantic_type->name ||
                semantic_type->generic_count > 0) {
                return NULL;
            }

            return ir_type_get_primitive(builder->module, IR_TYPE_I32);

        }

        case SEMANTIC_TYPE_INTEGER_LITERAL:
        case SEMANTIC_TYPE_FLOAT_LITERAL:
        case SEMANTIC_TYPE_UNKNOWN:
        default:
            return NULL;
    }

    return ir_type_get_primitive(
        builder->module,
        kind
    );
}

/* =====================================================
   Aggregate type construction
   ===================================================== */

bool ir_builder_build_aggregate_types(
    IRBuilder* builder
) {
    if (!builder || builder->aggregate_types_built) {
        return false;
    }

    const SemanticModel* model = builder->semantic_model;

    /*
     * Pass 1:
     * Create all aggregate type declarations first.
     */

    for (SemanticStruct* structure = model->structures;
         structure;
         structure = structure->next) {

        if (!structure->name ||
            structure->generic_count > 0) {
            return false;
        }

        if (!ir_builder_get_or_create_aggregate_type(
                builder,
                structure->name,
                IR_TYPE_STRUCT
            )) {
            return false;
        }
    }

    for (SemanticEnum* enumeration = model->enumerations;
         enumeration;
         enumeration = enumeration->next) {

        if (!enumeration->name) {
            return false;
        }

        if (!ir_builder_get_or_create_aggregate_type(
                builder,
                enumeration->name,
                IR_TYPE_ENUM
            )) {
            return false;
        }
    }

    /*
     * Pass 2:
     * Populate struct fields.
     */

    for (SemanticStruct* structure = model->structures;
         structure;
         structure = structure->next) {

        IRType* ir_type = ir_builder_find_aggregate_type(
            builder,
            structure->name,
            IR_TYPE_STRUCT
        );

        if (!ir_type || ir_type->fields) {
            return false;
        }

        for (SemanticField* field = structure->fields;
             field;
             field = field->next) {

            if (!field->name || !field->type) {
                return false;
            }

            IRType* field_type = ir_builder_get_type(
                builder,
                field->type
            );

            if (!field_type) {
                return false;
            }

            if (!ir_type_add_field(
                    ir_type,
                    field->name,
                    field_type
                )) {
                return false;
            }
        }
    }

    /*
     * Pass 3:
     * Populate enum variants and payload types.
     */

    for (SemanticEnum* enumeration = model->enumerations;
         enumeration;
         enumeration = enumeration->next) {

        IRType* ir_type = ir_builder_find_aggregate_type(
            builder,
            enumeration->name,
            IR_TYPE_ENUM
        );

        if (!ir_type || ir_type->variants) {
            return false;
        }

        for (SemanticEnumVariant* variant = enumeration->variants;
             variant;
             variant = variant->next) {

            if (!variant->name) {
                return false;
            }

            IRType** payload_types = NULL;

            if (variant->payload_count > 0) {
                payload_types = calloc(
                    variant->payload_count,
                    sizeof(IRType*)
                );

                if (!payload_types) {
                    return false;
                }

                bool valid = true;

                for (size_t i = 0;
                     i < variant->payload_count;
                     i++) {

                    if (!variant->payload_types ||
                        !variant->payload_types[i]) {
                        valid = false;
                        break;
                    }

                    payload_types[i] = ir_builder_get_type(
                        builder,
                        variant->payload_types[i]
                    );

                    if (!payload_types[i]) {
                        valid = false;
                        break;
                    }
                }

                if (!valid) {
                    free(payload_types);
                    return false;
                }
            }

            bool added = ir_type_add_variant(
                ir_type,
                variant->name,
                payload_types,
                variant->payload_count
            );

            free(payload_types);

            if (!added) {
                return false;
            }
        }
    }

    builder->aggregate_types_built = true;

    return true;
}

/* =====================================================
   Function signature construction
   ===================================================== */

bool ir_builder_build_function_signatures(
    IRBuilder* builder
) {
    if (!builder ||
        !builder->module ||
        !builder->semantic_model ||
        builder->function_signatures_built) {
        return false;
    }

    if (!builder->aggregate_types_built &&
        !ir_builder_build_aggregate_types(builder)) {
        return false;
    }

    for (
        const SemanticFunction* function =
            builder->semantic_model->functions;
        function;
        function = function->next
    ) {
        if (!function->name ||
            !function->return_type ||
            !function->declaration) {
            return false;
        }

        IRType* return_type = ir_builder_get_type(
            builder,
            function->return_type
        );

        if (!return_type) {
            return false;
        }

        bool is_external =
            function->declaration->is_external;

        IRFunction* ir_function = ir_function_new(
            builder->module,
            function->name,
            return_type,
            is_external
        );

        if (!ir_function) {
            return false;
        }

        if (is_external) {

            if (!function->declaration->abi_name ||
                strcmp(
                    function->declaration->abi_name,
                    "C"
                ) != 0) {
                return false;
            }

            ir_function->calling_convention =
                IR_CALLING_CONVENTION_C;
        }

        for (
            const SemanticParameter* parameter =
                function->parameters;
            parameter;
            parameter = parameter->next
        ) {
            if (!parameter->declaration ||
                !parameter->declaration->name ||
                !parameter->type) {
                return false;
            }

            IRType* parameter_type = ir_builder_get_type(
                builder,
                parameter->type
            );

            if (!parameter_type) {
                return false;
            }

            if (!ir_function_add_parameter(
                    ir_function,
                    parameter->declaration->name,
                    parameter_type
                )) {
                return false;
            }
        }
    }

    builder->function_signatures_built = true;

    return true;
}

/* =====================================================
   Function entry block construction
   ===================================================== */

bool ir_builder_build_function_entries(
    IRBuilder* builder
) {
    if (!builder ||
        !builder->module ||
        !builder->semantic_model ||
        !builder->function_signatures_built ||
        builder->function_entries_built) {
        return false;
    }

    for (
        const SemanticFunction* function =
            builder->semantic_model->functions;
        function;
        function = function->next
    ) {
        if (!function->declaration) {
            return false;
        }

        if (!function->declaration->body) {
            continue;
        }

        IRFunction* ir_function = NULL;

        for (
            IRFunction* current = builder->module->functions;
            current;
            current = current->next
        ) {
            if (current->name &&
                function->name &&
                strcmp(current->name, function->name) == 0) {
                ir_function = current;
                break;
            }
        }

        if (!ir_function ||
            ir_function->is_external ||
            ir_function->first_block) {
            return false;
        }

        IRBasicBlock* entry = ir_block_new(
            ir_function,
            "entry"
        );

        if (!entry) {
            return false;
        }
    }

    builder->function_entries_built = true;

    return true;
}

static bool ir_builder_build_struct_initializer(
    IRBuilder* builder,
    IRValue* target_address,
    IRType* struct_type,
    const AstExpr* initializer
);


static IRValue* ir_builder_build_integer_constant(
    IRBuilder* builder,
    const AstExpr* expression
);

static IRValue* ir_builder_build_lvalue_address(
    IRBuilder* builder,
    const AstExpr* expression
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !expression) {
        return NULL;
    }

    /*
     * Identifier: local variable or parameter.
     */
    if (expression->kind == AST_EXPR_IDENTIFIER) {
        SemanticSymbol* symbol =
            semantic_model_resolve_identifier(
                builder->semantic_model,
                expression
            );

        if (!symbol) {
            return NULL;
        }

        IRBuilderLocal* local =
            ir_builder_find_local(builder, symbol);

        fprintf(
            stderr,
            "[ARRAY LOCAL DEBUG] name=%s symbol=%p "
            "kind=%d local=%p address=%p address_type=%p "
            "address_kind=%d element_kind=%d\n",
            symbol->name ? symbol->name : "(null)",
            (void*)symbol,
            (int)symbol->kind,
            (void*)local,
            local ? (void*)local->address : NULL,
            local && local->address
                ? (void*)local->address->type : NULL,
            local && local->address && local->address->type
                ? (int)local->address->type->kind : -1,
            local && local->address &&
                local->address->type &&
                local->address->type->element_type
                ? (int)local->address->type->element_type->kind : -1
        );

        if (local) {
            return local->address;
        }

        /*
         * Materialize by-value parameters in local storage.
         */
        if (symbol->kind == SEMANTIC_SYMBOL_PARAMETER) {
            IRParameter* parameter = NULL;

            for (
                IRParameter* item =
                    builder->current_function->parameters;
                item;
                item = item->next
            ) {
                if (item->name &&
                    symbol->name &&
                    strcmp(item->name, symbol->name) == 0) {
                    parameter = item;
                    break;
                }
            }

            if (!parameter ||
                !parameter->value ||
                !parameter->value->type) {
                return NULL;
            }

            IRType* pointer_type =
                ir_type_new_pointer(
                    builder->module,
                    parameter->value->type
                );

            if (!pointer_type) {
                return NULL;
            }

            IRInstruction* allocation =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_ALLOCA,
                    pointer_type,
                    NULL,
                    0,
                    (IRLocation){1, 1}
                );

            if (!allocation ||
                !ir_block_append_instruction(
                    builder->current_block,
                    allocation
                )) {
                return NULL;
            }

            IRValue* operands[] = {
                allocation->result,
                parameter->value
            };

            IRInstruction* store =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_STORE,
                    NULL,
                    operands,
                    2,
                    (IRLocation){1, 1}
                );

            if (!store ||
                !ir_block_append_instruction(
                    builder->current_block,
                    store
                )) {
                return NULL;
            }

            if (!ir_builder_register_local(
                    builder,
                    symbol,
                    allocation->result
                )) {
                return NULL;
            }

            return allocation->result;
        }

        return NULL;
    }

    const SemanticExpressionInfo* info =
        semantic_model_get_expression_info(
            builder->semantic_model,
            expression
        );

    if (!info ||
        !info->type ||
        !info->is_lvalue) {
        return NULL;
    }

    /*
     * Array element access.
     */
    if (expression->kind == AST_EXPR_INDEX) {

        const SemanticExpressionInfo* object_info =
            semantic_model_get_expression_info(
                builder->semantic_model,
                expression->index.object
            );

        /*
         * Pointer element access:
         * ptr[i] -> pointer to the pointed element.
         */
        if (object_info &&
            object_info->type &&
            object_info->type->kind == SEMANTIC_TYPE_POINTER) {

            IRValue* pointer_value =
                ir_builder_build_integer_constant(
                    builder,
                    expression->index.object
                );

            IRType* pointer_type =
                ir_builder_get_type(
                    builder,
                    object_info->type
                );

            IRType* element_type =
                ir_builder_get_type(
                    builder,
                    info->type
                );

            if (!pointer_value ||
                !pointer_type ||
                !element_type ||
                pointer_value->type != pointer_type ||
                pointer_type->kind != IR_TYPE_POINTER ||
                pointer_type->element_type != element_type) {
                return NULL;
            }

            IRValue* index_value =
                ir_builder_build_integer_constant(
                    builder,
                    expression->index.index
                );

            if (!index_value ||
                !index_value->type ||
                index_value->type->kind < IR_TYPE_I8 ||
                index_value->type->kind > IR_TYPE_U64) {
                return NULL;
            }

            IRType* element_pointer_type =
                ir_type_new_pointer(
                    builder->module,
                    element_type
                );

            if (!element_pointer_type) {
                return NULL;
            }

            IRValue* operands[] = {
                pointer_value,
                index_value
            };

            IRInstruction* gep =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_GET_ELEMENT_PTR,
                    element_pointer_type,
                    operands,
                    2,
                    (IRLocation){1, 1}
                );

            if (!gep) {
                return NULL;
            }

            gep->gep_mode = IR_GEP_POINTER_INDEX;

            if (!ir_block_append_instruction(
                    builder->current_block,
                    gep
                )) {
                return NULL;
            }

            return gep->result;
        }

        if (!expression->index.object ||
            !expression->index.index) {
            return NULL;
        }

        IRValue* array_address =
            ir_builder_build_lvalue_address(
                builder,
                expression->index.object
            );

        if (!array_address ||
            !array_address->type ||
            array_address->type->kind != IR_TYPE_POINTER ||
            !array_address->type->element_type ||
            array_address->type->element_type->kind != IR_TYPE_ARRAY) {
            return NULL;
        }

        IRType* array_type =
            array_address->type->element_type;

        if (!array_type->element_type ||
            array_type->array_size == 0) {
            return NULL;
        }

        IRValue* index_value =
            ir_builder_build_integer_constant(
                builder,
                expression->index.index
            );

        if (!index_value ||
            !index_value->type ||
            index_value->type->kind < IR_TYPE_I8 ||
            index_value->type->kind > IR_TYPE_U64) {
            return NULL;
        }

        IRType* element_pointer_type =
            ir_type_new_pointer(
                builder->module,
                array_type->element_type
            );

        if (!element_pointer_type) {
            return NULL;
        }

        IRValue* operands[] = {
            array_address,
            index_value
        };

        IRInstruction* gep =
            ir_instruction_new(
                builder->current_function,
                IR_OP_GET_ELEMENT_PTR,
                element_pointer_type,
                operands,
                2,
                (IRLocation){1, 1}
            );

        if (!gep ||
            !ir_block_append_instruction(
                builder->current_block,
                gep
            )) {
            return NULL;
        }

        return gep->result;
    }

    /*
     * Struct field access.
     */
    if (expression->kind == AST_EXPR_MEMBER &&
        !expression->member.is_variant_access) {

        if (!info->resolved_field ||
            !expression->member.object) {
            return NULL;
        }

        const SemanticExpressionInfo* object_info =
            semantic_model_get_expression_info(
                builder->semantic_model,
                expression->member.object
            );

        if (!object_info || !object_info->type) {
            return NULL;
        }

        IRValue* object_address = NULL;

        if (object_info->type->kind ==
            SEMANTIC_TYPE_POINTER) {

            object_address =
                ir_builder_build_integer_constant(
                    builder,
                    expression->member.object
                );

        } else {

            object_address =
                ir_builder_build_lvalue_address(
                    builder,
                    expression->member.object
                );
        }

        if (!object_address ||
            !object_address->type ||
            object_address->type->kind != IR_TYPE_POINTER ||
            !object_address->type->element_type ||
            object_address->type->element_type->kind != IR_TYPE_STRUCT) {
            return NULL;
        }

        IRType* structure_type =
            object_address->type->element_type;

        IRTypeField* ir_field = structure_type->fields;

        size_t field_index = 0;

        while (ir_field &&
               field_index < info->resolved_field->index) {
            ir_field = ir_field->next;
            field_index++;
        }

        if (!ir_field ||
            !ir_field->type ||
            ir_field->type !=
                ir_builder_get_type(
                    builder,
                    info->resolved_field->type
                )) {
            return NULL;
        }

        IRType* field_pointer_type =
            ir_type_new_pointer(
                builder->module,
                ir_field->type
            );

        if (!field_pointer_type) {
            return NULL;
        }

        IRValue* operands[] = {
            object_address
        };

        IRInstruction* gep =
            ir_instruction_new(
                builder->current_function,
                IR_OP_GET_ELEMENT_PTR,
                field_pointer_type,
                operands,
                1,
                (IRLocation){1, 1}
            );

        if (!gep) {
            return NULL;
        }

        gep->field_index =
            info->resolved_field->index;

        if (!ir_block_append_instruction(
                builder->current_block,
                gep
            )) {
            return NULL;
        }

        return gep->result;
    }

    /*
     * Pointer dereference: *pointer
     *
     * The pointer value itself is the address
     * of the dereferenced object.
     */
    if (expression->kind == AST_EXPR_UNARY &&
        expression->unary.op == AST_OP_DEREFERENCE) {

        IRValue* pointer_value =
            ir_builder_build_integer_constant(
                builder,
                expression->unary.operand
            );

        if (!pointer_value ||
            !pointer_value->type ||
            pointer_value->type->kind != IR_TYPE_POINTER ||
            pointer_value->type->element_type !=
                ir_builder_get_type(
                    builder,
                    info->type
                )) {
            return NULL;
        }

        return pointer_value;
    }

    return NULL;
}

static IRValue* ir_builder_build_integer_constant(
    IRBuilder* builder,
    const AstExpr* expression
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !expression) {
        return NULL;
    }

    const SemanticExpressionInfo* info =
        semantic_model_get_expression_info(
            builder->semantic_model,
            expression
        );

    fprintf(
        stderr,
        "[IR ARG DEBUG] expression_kind=%d info=%p type=%p "
        "type_kind=%d is_signed=%d\n",
        (int)expression->kind,
        (void*)info,
        info ? (void*)info->type : NULL,
        info && info->type ? (int)info->type->kind : -1,
        info && info->type ? (int)info->type->is_signed : -1
    );

    if (!info || !info->type) {
        return NULL;
    }

    if (expression->kind == AST_EXPR_CALL) {
        IRInstruction* call =
            ir_builder_build_call(
                builder,
                expression
            );

        return call ? call->result : NULL;
    }

    if (expression->kind == AST_EXPR_STRUCT_INIT) {
        IRType* struct_type = ir_builder_get_type(builder, info->type);
        if (!struct_type || struct_type->kind != IR_TYPE_STRUCT) {
            return NULL;
        }

        IRType* ptr_type = ir_type_new_pointer(builder->module, struct_type);
        if (!ptr_type) {
            return NULL;
        }

        IRInstruction* temp_alloc = ir_instruction_new(
            builder->current_function,
            IR_OP_ALLOCA,
            ptr_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );
        if (!temp_alloc ||
            !ir_block_append_instruction(builder->current_block, temp_alloc)) {
            return NULL;
        }

        if (!ir_builder_build_struct_initializer(
                builder,
                temp_alloc->result,
                struct_type,
                expression
            )) {
            return NULL;
        }

        IRValue* operands[] = { temp_alloc->result };
        IRInstruction* load = ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            struct_type,
            operands,
            1,
            (IRLocation){1, 1}
        );
        if (!load ||
            !ir_block_append_instruction(builder->current_block, load)) {
            return NULL;
        }

        return load->result;
    }

    /*
     * String constant.
     */
    if (expression->kind == AST_EXPR_STRING &&
        info->type->kind == SEMANTIC_TYPE_STRING) {

        IRType* str_type = ir_builder_get_type(builder, info->type);

        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            str_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );
        if (!constant ||
            !ir_instruction_set_string_constant(constant, expression->string_value) ||
            !ir_block_append_instruction(builder->current_block, constant)) {
            return NULL;
        }
        return constant->result;
    }

    /*
     * Enum constant.
     */   
    if (expression->kind == AST_EXPR_MEMBER &&
        expression->member.is_variant_access &&
        info->resolved_variant) {
        IRType* i32_type = ir_type_get_primitive(builder->module, IR_TYPE_I32);
        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            i32_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );
        if (!constant ||
            !ir_instruction_set_signed_constant(constant, (int64_t)info->resolved_variant->index) ||
            !ir_block_append_instruction(builder->current_block, constant)) {
            return NULL;
        }
        // Cast result to enum type or return directly if types match
        return constant->result;
    }

    /*
     * Cast operations.
     */
    if (expression->kind == AST_EXPR_CAST) {
        IRType* target_type = ir_builder_get_type(builder, info->type);
        IRValue* source_val = ir_builder_build_integer_constant(
            builder,
            expression->cast.expression
        );

        if (!source_val || !target_type) {
            return NULL;
        }

        if (source_val->type == target_type) {
            return source_val;
        }

        IRValue* operands[] = { source_val };
        IRInstruction* cast_inst = ir_instruction_new(
            builder->current_function,
            IR_OP_CAST,
            target_type,
            operands,
            1,
            (IRLocation){1, 1}
        );

        if (!cast_inst ||
            !ir_block_append_instruction(builder->current_block, cast_inst)) {
            return NULL;
        }

        return cast_inst->result;
    }

    /*
     * Array value.
     * Arrays are passed to functions by value.
     */
    if (info->type->kind == SEMANTIC_TYPE_ARRAY) {

        if (expression->kind != AST_EXPR_IDENTIFIER) {
            return NULL;
        }

        SemanticSymbol* symbol =
            semantic_model_resolve_identifier(
                builder->semantic_model,
                expression
            );

        if (!symbol) {
            return NULL;
        }

        IRType* array_type =
            ir_builder_get_type(
                builder,
                info->type
            );

        if (!array_type ||
            array_type->kind != IR_TYPE_ARRAY) {
            return NULL;
        }

        /*
         * A parameter already contains the array value.
         */
        if (symbol->kind == SEMANTIC_SYMBOL_PARAMETER) {

            for (
                IRParameter* parameter =
                    builder->current_function->parameters;
                parameter;
                parameter = parameter->next
            ) {
                if (parameter->name &&
                    symbol->name &&
                    strcmp(
                        parameter->name,
                        symbol->name
                    ) == 0) {

                    if (!parameter->value ||
                        parameter->value->type != array_type) {
                        return NULL;
                    }

                    return parameter->value;
                }
            }

            return NULL;
        }

        /*
         * A local array is stored in memory.
         * Load the complete array value for the call.
         */
        if (symbol->kind == SEMANTIC_SYMBOL_VARIABLE ||
            symbol->kind == SEMANTIC_SYMBOL_CONSTANT) {

            IRBuilderLocal* local =
                ir_builder_find_local(
                    builder,
                    symbol
                );

            if (!local ||
                !local->address ||
                !local->address->type ||
                local->address->type->kind != IR_TYPE_POINTER ||
                local->address->type->element_type != array_type) {
                return NULL;
            }

            IRValue* operands[] = {
                local->address
            };

            IRInstruction* load =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_LOAD,
                    array_type,
                    operands,
                    1,
                    (IRLocation){1, 1}
                );

            if (!load ||
                !ir_block_append_instruction(
                    builder->current_block,
                    load
                )) {
                return NULL;
            }

            return load->result;
        }

        return NULL;
    }

    /*
     * Struct value passed by value (e.g., option_unwrap_or(opt, 0)).
     */
    if (info->type->kind == SEMANTIC_TYPE_STRUCT) {
        if (expression->kind != AST_EXPR_IDENTIFIER) {
            return NULL;
        }

        SemanticSymbol* symbol =
            semantic_model_resolve_identifier(
                builder->semantic_model,
                expression
            );

        if (!symbol) {
            return NULL;
        }

        IRType* struct_type = ir_builder_get_type(builder, info->type);
        if (!struct_type || struct_type->kind != IR_TYPE_STRUCT) {
            return NULL;
        }

        if (symbol->kind == SEMANTIC_SYMBOL_PARAMETER) {
            for (
                IRParameter* parameter = builder->current_function->parameters;
                parameter;
                parameter = parameter->next
            ) {
                if (parameter->name &&
                    symbol->name &&
                    strcmp(parameter->name, symbol->name) == 0) {
                    if (!parameter->value || parameter->value->type != struct_type) {
                        return NULL;
                    }
                    return parameter->value;
                }
            }
            return NULL;
        }

        if (symbol->kind == SEMANTIC_SYMBOL_VARIABLE ||
            symbol->kind == SEMANTIC_SYMBOL_CONSTANT) {
            IRBuilderLocal* local = ir_builder_find_local(builder, symbol);
            if (!local ||
                !local->address ||
                !local->address->type ||
                local->address->type->kind != IR_TYPE_POINTER ||
                local->address->type->element_type != struct_type) {
                return NULL;
            }

            IRValue* operands[] = { local->address };
            IRInstruction* load = ir_instruction_new(
                builder->current_function,
                IR_OP_LOAD,
                struct_type,
                operands,
                1,
                (IRLocation){1, 1}
            );
            if (!load || !ir_block_append_instruction(builder->current_block, load)) {
                return NULL;
            }
            return load->result;
        }

        return NULL;
    }

    /*
     * Pointer address-of and dereference.
     */
    if (expression->kind == AST_EXPR_UNARY) {

        if (expression->unary.op == AST_OP_ADDRESS_OF) {

            IRValue* address =
                ir_builder_build_lvalue_address(
                    builder,
                    expression->unary.operand
                );

            IRType* expected_type =
                ir_builder_get_type(
                    builder,
                    info->type
                );

            if (!address ||
                !expected_type ||
                address->type != expected_type) {
                return NULL;
            }

            return address;
        }

        if (expression->unary.op == AST_OP_DEREFERENCE) {

            IRValue* address =
                ir_builder_build_lvalue_address(
                    builder,
                    expression
                );

            IRType* result_type =
                ir_builder_get_type(
                    builder,
                    info->type
                );

            if (!address ||
                !result_type ||
                !address->type ||
                address->type->kind != IR_TYPE_POINTER ||
                address->type->element_type != result_type) {
                return NULL;
            }

            IRValue* operands[] = {
                address
            };

            IRInstruction* load =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_LOAD,
                    result_type,
                    operands,
                    1,
                    (IRLocation){1, 1}
                );

            if (!load ||
                !ir_block_append_instruction(
                    builder->current_block,
                    load
                )) {
                return NULL;
            }

            return load->result;
        }
    }

    /*
     * Struct field read.
     */
    if (expression->kind == AST_EXPR_MEMBER &&
        !expression->member.is_variant_access) {

        bool field_is_bool =
            info->type->kind == SEMANTIC_TYPE_BOOL;

        bool field_is_char =
            info->type->kind == SEMANTIC_TYPE_CHAR;

        /*
        bool field_is_signed_integer =
            info->type->kind == SEMANTIC_TYPE_INTEGER &&
            info->type->is_signed;
        */

        bool field_is_integer =
            info->type->kind == SEMANTIC_TYPE_INTEGER;

        bool field_is_float =
            info->type->kind == SEMANTIC_TYPE_FLOAT;

        bool field_is_pointer =
            info->type->kind == SEMANTIC_TYPE_POINTER;

        bool field_is_string =
            info->type->kind == SEMANTIC_TYPE_STRING;

        bool field_is_enum =
            info->type->kind == SEMANTIC_TYPE_ENUM;

        if (!field_is_bool &&
            !field_is_char &&
            !field_is_integer &&
            !field_is_float &&
            !field_is_pointer &&
            !field_is_string &&
            !field_is_enum) {
            return NULL;
        }

        IRType* field_type =
            ir_builder_get_type(
                builder,
                info->type
            );

        if (!field_type) {
            return NULL;
        }

        IRValue* field_address =
            ir_builder_build_lvalue_address(
                builder,
                expression
            );

        if (!field_address ||
            !field_address->type ||
            field_address->type->kind != IR_TYPE_POINTER ||
            field_address->type->element_type != field_type) {
            return NULL;
        }

        IRValue* operands[] = {
            field_address
        };

        IRInstruction* load =
            ir_instruction_new(
                builder->current_function,
                IR_OP_LOAD,
                field_type,
                operands,
                1,
                (IRLocation){1, 1}
            );

        if (!load ||
            !ir_block_append_instruction(
                builder->current_block,
                load
            )) {
            return NULL;
        }

        return load->result;
    }

    /*
     * Array element read.
     */
    if (expression->kind == AST_EXPR_INDEX) {

        bool element_is_valid =
            info->type->kind == SEMANTIC_TYPE_BOOL ||
            info->type->kind == SEMANTIC_TYPE_CHAR ||
            info->type->kind == SEMANTIC_TYPE_INTEGER ||
            info->type->kind == SEMANTIC_TYPE_FLOAT ||
            info->type->kind == SEMANTIC_TYPE_POINTER ||
            info->type->kind == SEMANTIC_TYPE_STRING ||
            info->type->kind == SEMANTIC_TYPE_ENUM;

        if (!element_is_valid) {
            return NULL;
        }


        IRType* element_type =
            ir_builder_get_type(
                builder,
                info->type
            );

        if (!element_type) {
            return NULL;
        }

        IRValue* element_address =
            ir_builder_build_lvalue_address(
                builder,
                expression
            );

        if (!element_address ||
            !element_address->type ||
            element_address->type->kind != IR_TYPE_POINTER ||
            element_address->type->element_type != element_type) {

            fprintf(
                stderr,
                "[ARRAY FLOAT DEBUG] address=%p address_type=%p "
                "address_kind=%d address_element=%p expected_element=%p\n",
                (void*)element_address,
                element_address
                    ? (void*)element_address->type : NULL,
                element_address && element_address->type
                    ? (int)element_address->type->kind : -1,
                element_address &&
                    element_address->type &&
                    element_address->type->kind == IR_TYPE_POINTER
                    ? (void*)element_address->type->element_type : NULL,
                (void*)element_type
            );

            return NULL;
        }

        IRValue* operands[] = {
            element_address
        };

        IRInstruction* load =
            ir_instruction_new(
                builder->current_function,
                IR_OP_LOAD,
                element_type,
                operands,
                1,
                (IRLocation){1, 1}
            );

        if (!load ||
            !ir_block_append_instruction(
                builder->current_block,
                load
            )) {
            return NULL;
        }

        return load->result;
    }

    bool is_bool =
        info->type->kind == SEMANTIC_TYPE_BOOL;

    bool is_char =
        info->type->kind == SEMANTIC_TYPE_CHAR;

    bool is_signed_integer =
        info->type->kind == SEMANTIC_TYPE_INTEGER &&
        info->type->is_signed;

    bool is_unsigned_integer =
        info->type->kind == SEMANTIC_TYPE_INTEGER &&
        !info->type->is_signed;

    bool is_float =
        info->type->kind == SEMANTIC_TYPE_FLOAT;

    bool is_pointer =
        info->type->kind == SEMANTIC_TYPE_POINTER;

    bool is_string =
        info->type->kind == SEMANTIC_TYPE_STRING;

    bool is_enum =
        info->type->kind == SEMANTIC_TYPE_ENUM;

    if (!is_bool &&
        !is_char &&
        !is_signed_integer &&
        !is_unsigned_integer &&
        !is_float &&
        !is_pointer &&
        !is_string &&
        !is_enum) {
        return NULL;
    }


    IRType* result_type = ir_builder_get_type(
        builder,
        info->type
    );

    fprintf(
        stderr,
        "[INTEGER TYPE DEBUG] semantic_kind=%d signed=%d "
        "bits=%u result_type=%p result_kind=%d\n",
        (int)info->type->kind,
        (int)info->type->is_signed,
        (unsigned)info->type->bit_width,
        (void*)result_type,
        result_type ? (int)result_type->kind : -1
    );

    if (!result_type) {
        return NULL;
    }

    if (is_bool && result_type->kind != IR_TYPE_BOOL) {
        return NULL;
    }

    if (is_char && result_type->kind != IR_TYPE_CHAR) {
        return NULL;
    }

    if (is_signed_integer &&
        (result_type->kind < IR_TYPE_I8 ||
         result_type->kind > IR_TYPE_I64)) {
        return NULL;
    }

    if (is_unsigned_integer &&
        (result_type->kind < IR_TYPE_U8 ||
         result_type->kind > IR_TYPE_U64)) {
        return NULL;
    }

    if (is_float &&
        result_type->kind != IR_TYPE_F32 &&
        result_type->kind != IR_TYPE_F64) {
        return NULL;
    }

    if (is_pointer &&
        result_type->kind != IR_TYPE_POINTER) {
        return NULL;
    }

    /*
     * Identifier.
     */
    if (expression->kind == AST_EXPR_IDENTIFIER) {
        SemanticSymbol* symbol =
            semantic_model_resolve_identifier(
                builder->semantic_model,
                expression
            );

        if (!symbol) {
            return NULL;
        }

        if (symbol->kind == SEMANTIC_SYMBOL_PARAMETER) {
            for (
                IRParameter* parameter =
                    builder->current_function->parameters;
                parameter;
                parameter = parameter->next
            ) {
                if (parameter->name &&
                    symbol->name &&
                    strcmp(parameter->name, symbol->name) == 0) {

                    if (!parameter->value ||
                        parameter->value->type != result_type) {
                        return NULL;
                    }

                    return parameter->value;
                }
            }

            return NULL;
        }

        if (symbol->kind == SEMANTIC_SYMBOL_VARIABLE ||
            symbol->kind == SEMANTIC_SYMBOL_CONSTANT ||
            symbol->kind == SEMANTIC_SYMBOL_LOOP_VARIABLE) {

            IRBuilderLocal* local =
                ir_builder_find_local(builder, symbol);

            if (!local ||
                !local->address ||
                local->address->type->kind != IR_TYPE_POINTER ||
                local->address->type->element_type != result_type) {
                return NULL;
            }

            IRValue* operands[] = {
                local->address
            };

            IRInstruction* load = ir_instruction_new(
                builder->current_function,
                IR_OP_LOAD,
                result_type,
                operands,
                1,
                (IRLocation){1, 1}
            );

            if (!load ||
                !ir_block_append_instruction(
                    builder->current_block,
                    load
                )) {
                return NULL;
            }

            return load->result;
        }

        return NULL;
    }

    /*
     * Integer constant.
     */
    if (expression->kind == AST_EXPR_INTEGER &&
        is_signed_integer) {

        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            result_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

        if (!constant) {
            fprintf(
                stderr,
                "[IR INTEGER DEBUG] ir_instruction_new failed\n"
            );
            return NULL;
        }

        if (!ir_instruction_set_signed_constant(
                constant,
                (int64_t)expression->integer_value
            )) {
            fprintf(
                stderr,
                "[IR INTEGER DEBUG] set_signed_constant failed "
                "result_type=%p kind=%d value=%lld\n",
                (void*)result_type,
                (int)result_type->kind,
                (long long)expression->integer_value
            );
            return NULL;
        }

        if (!ir_block_append_instruction(
                builder->current_block,
                constant
            )) {
            fprintf(
                stderr,
                "[IR INTEGER DEBUG] append_instruction failed\n"
            );
            return NULL;
        }

        return constant->result;
    }

    /*
     * Unsigned integer constant.
     */
    if (expression->kind == AST_EXPR_INTEGER &&
        is_unsigned_integer) {

        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            result_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

        if (!constant ||
            !ir_instruction_set_unsigned_constant(
                constant,
                (uint64_t)expression->integer_value
            ) ||
            !ir_block_append_instruction(
                builder->current_block,
                constant
            )) {
            return NULL;
        }

        return constant->result;
    }

    /*
     * Floating-point constant.
     */
    if (expression->kind == AST_EXPR_FLOAT && is_float) {
        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            result_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

        if (!constant ||
            !ir_instruction_set_float_constant(
                constant,
                expression->float_value
            ) ||
            !ir_block_append_instruction(
                builder->current_block,
                constant
            )) {
            return NULL;
        }

        return constant->result;
    }

    /*
     * Character constant.
     */
    if (expression->kind == AST_EXPR_CHAR && is_char) {
        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            result_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

        if (!constant ||
            !ir_instruction_set_char_constant(
                constant,
                expression->char_value
            ) ||
            !ir_block_append_instruction(
                builder->current_block,
                constant
            )) {
            return NULL;
        }

        return constant->result;
    }

    /*
     * Boolean constant.
     */
    if (expression->kind == AST_EXPR_BOOLEAN && is_bool) {
        IRInstruction* constant = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            result_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

        if (!constant ||
            !ir_instruction_set_bool_constant(
                constant,
                expression->boolean_value
            ) ||
            !ir_block_append_instruction(
                builder->current_block,
                constant
            )) {
            return NULL;
        }

        return constant->result;
    }

    /*
     * Binary operations.
     */
    if (expression->kind == AST_EXPR_BINARY) {
        IROpcode opcode;

        switch (expression->binary.op) {
            case AST_OP_ADD:
                opcode = IR_OP_ADD;
                break;

            case AST_OP_SUB:
                opcode = IR_OP_SUB;
                break;

            case AST_OP_MUL:
                opcode = IR_OP_MUL;
                break;

            case AST_OP_DIV:
                opcode = IR_OP_DIV;
                break;

            case AST_OP_MOD:
                opcode = IR_OP_MOD;
                break;

            case AST_OP_EQUAL:
                opcode = IR_OP_EQUAL;
                break;

            case AST_OP_NOT_EQUAL:
                opcode = IR_OP_NOT_EQUAL;
                break;

            case AST_OP_LESS:
                opcode = IR_OP_LESS;
                break;

            case AST_OP_LESS_EQUAL:
                opcode = IR_OP_LESS_EQUAL;
                break;

            case AST_OP_GREATER:
                opcode = IR_OP_GREATER;
                break;

            case AST_OP_GREATER_EQUAL:
                opcode = IR_OP_GREATER_EQUAL;
                break;

            case AST_OP_LOGICAL_AND:
                opcode = IR_OP_LOGICAL_AND;
                break;

            case AST_OP_LOGICAL_OR:
                opcode = IR_OP_LOGICAL_OR;
                break;

            case AST_OP_BIT_AND:
                opcode = IR_OP_BIT_AND;
                break;

            case AST_OP_BIT_OR:
                opcode = IR_OP_BIT_OR;
                break;

            default:
                return NULL;
        }

        IRValue* left = ir_builder_build_integer_constant(
            builder,
            expression->binary.left
        );

        IRValue* right = ir_builder_build_integer_constant(
            builder,
            expression->binary.right
        );

        if ((opcode == IR_OP_ADD || opcode == IR_OP_SUB) &&
            left && left->type &&
            left->type->kind == IR_TYPE_POINTER &&
            left->type->element_type &&
            right && right->type &&
            right->type->kind >= IR_TYPE_I8 &&
            right->type->kind <= IR_TYPE_U64) {

            IRValue* offset_val = right;
            if (opcode == IR_OP_SUB) {
                IRValue* neg_ops[] = { right };
                IRInstruction* neg = ir_instruction_new(
                    builder->current_function,
                    IR_OP_NEGATE,
                    right->type,
                    neg_ops,
                    1,
                    (IRLocation){1, 1}
                );
                if (!neg ||
                    !ir_block_append_instruction(builder->current_block, neg)) {
                    return NULL;
                }
                offset_val = neg->result;
            }

            IRValue* gep_ops[] = { left, offset_val };
            IRInstruction* gep = ir_instruction_new(
                builder->current_function,
                IR_OP_GET_ELEMENT_PTR,
                left->type,
                gep_ops,
                2,
                (IRLocation){1, 1}
            );
            if (!gep) {
                return NULL;
            }
            gep->gep_mode = IR_GEP_POINTER_INDEX;

            if (!ir_block_append_instruction(builder->current_block, gep)) {
                return NULL;
            }
            return gep->result;
        }

        if (!left || !right || left->type != right->type) {
            return NULL;
        }

        bool is_logical =
            opcode == IR_OP_LOGICAL_AND ||
            opcode == IR_OP_LOGICAL_OR;

        bool is_comparison =
            opcode == IR_OP_EQUAL ||
            opcode == IR_OP_NOT_EQUAL ||
            opcode == IR_OP_LESS ||
            opcode == IR_OP_LESS_EQUAL ||
            opcode == IR_OP_GREATER ||
            opcode == IR_OP_GREATER_EQUAL;

        if (is_logical) {
            if (left->type->kind != IR_TYPE_BOOL ||
                result_type->kind != IR_TYPE_BOOL) {
                return NULL;
            }
        } else if (is_comparison) {
            if (result_type->kind != IR_TYPE_BOOL) {
                return NULL;
            }
        } else {
            bool is_bitwise =
                opcode == IR_OP_BIT_AND ||
                opcode == IR_OP_BIT_OR;

            if (is_bitwise) {
                if ((!is_signed_integer && !is_unsigned_integer) ||
                    left->type != result_type) {
                    return NULL;
                }
            } else {
                if ((!is_signed_integer && !is_unsigned_integer && !is_float) ||
                    left->type != result_type) {
                    return NULL;
                }
            }
        }

        IRValue* operands[] = {
            left,
            right
        };

        IRInstruction* instruction = ir_instruction_new(
            builder->current_function,
            opcode,
            result_type,
            operands,
            2,
            (IRLocation){1, 1}
        );

        if (!instruction ||
            !ir_block_append_instruction(
                builder->current_block,
                instruction
            )) {
            return NULL;
        }

        return instruction->result;
    }

    /*
     * Unary operations.
     */
    if (expression->kind == AST_EXPR_UNARY) {
        IROpcode opcode;

        if (expression->unary.op == AST_OP_NEGATE) {
            if (!is_signed_integer && !is_float) {
                return NULL;
            }

            opcode = IR_OP_NEGATE;
        } else if (expression->unary.op == AST_OP_NOT) {
            if (!is_bool) {
                return NULL;
            }

            opcode = IR_OP_LOGICAL_NOT;
        } else {
            return NULL;
        }

        IRValue* operand = ir_builder_build_integer_constant(
            builder,
            expression->unary.operand
        );

        if (!operand || operand->type != result_type) {
            return NULL;
        }

        IRValue* operands[] = {
            operand
        };

        IRInstruction* instruction = ir_instruction_new(
            builder->current_function,
            opcode,
            result_type,
            operands,
            1,
            (IRLocation){1, 1}
        );

        if (!instruction ||
            !ir_block_append_instruction(
                builder->current_block,
                instruction
            )) {
            return NULL;
        }

        return instruction->result;
    }

    return NULL;
}

static IRInstruction* ir_builder_build_call(
    IRBuilder* builder,
    const AstExpr* expression
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !expression ||
        expression->kind != AST_EXPR_CALL) {
        return NULL;
    }

    SemanticFunction* semantic_function =
        semantic_model_resolve_call(
            builder->semantic_model,
            expression
        );
        
    fprintf(
        stderr,
        "[IR CALL TRACE] semantic_function=%p name=%s args=%zu\n",
        (void*)semantic_function,
        semantic_function && semantic_function->name
            ? semantic_function->name
            : "(null)",
        expression->call.argument_count
    );

    if (!semantic_function ||
        !semantic_function->name ||
        expression->call.argument_count !=
            semantic_function->parameter_count) {
        return NULL;
    }

    IRFunction* callee = NULL;

    for (
        IRFunction* function = builder->module->functions;
        function;
        function = function->next
    ) {
        if (function->name &&
            strcmp(
                function->name,
                semantic_function->name
            ) == 0) {
            callee = function;
            break;
        }
    }

    if (!callee ||
        callee->parameter_count !=
            semantic_function->parameter_count) {
        fprintf(
            stderr,
            "[IR CALL TRACE] Callee not found: %s\n",
            semantic_function->name
        );

        return NULL;
    }

    IRValue** arguments = NULL;

    if (expression->call.argument_count > 0) {
        arguments = calloc(
            expression->call.argument_count,
            sizeof(IRValue*)
        );

        if (!arguments) {
            return NULL;
        }
    }

    const SemanticParameter* semantic_parameter =
        semantic_function->parameters;

    IRParameter* ir_parameter = callee->parameters;

    for (
        size_t i = 0;
        i < expression->call.argument_count;
        i++
    ) {
        if (!semantic_parameter ||
            !ir_parameter ||
            !expression->call.arguments[i] ||
            !semantic_parameter->type) {
            free(arguments);
            return NULL;
        }

        IRValue* argument =
            ir_builder_build_integer_constant(
                builder,
                expression->call.arguments[i]
            );

        IRType* expected_type =
            ir_builder_get_type(
                builder,
                semantic_parameter->type
            );

        if (!argument ||
            !expected_type ||
            argument->type != expected_type ||
            !ir_parameter->value ||
            ir_parameter->value->type != expected_type) {

            fprintf(
                stderr,
                "[IR CALL DEBUG] argument=%p expected=%p "
                "argument_type=%p parameter_value=%p "
                "parameter_type=%p index=%zu\n",
                (void*)argument,
                (void*)expected_type,
                argument ? (void*)argument->type : NULL,
                ir_parameter ? (void*)ir_parameter->value : NULL,
                (ir_parameter && ir_parameter->value)
                    ? (void*)ir_parameter->value->type
                    : NULL,
                i
            );

            free(arguments);
            return NULL;
        }

        arguments[i] = argument;

        semantic_parameter = semantic_parameter->next;
        ir_parameter = ir_parameter->next;
    }

    IRType* return_type = NULL;

    if (!semantic_function->return_type) {
        free(arguments);
        return NULL;
    }

    if (semantic_function->return_type->kind !=
        SEMANTIC_TYPE_VOID) {
        return_type = ir_builder_get_type(
            builder,
            semantic_function->return_type
        );

        if (!return_type) {
            free(arguments);
            return NULL;
        }
    }

    IRInstruction* instruction =
        ir_instruction_new(
            builder->current_function,
            IR_OP_CALL,
            return_type,
            arguments,
            expression->call.argument_count,
            (IRLocation){
                expression->location.line,
                expression->location.column
            }
        );

    free(arguments);

    fprintf(
        stderr,
        "[IR CALL TRACE] instruction=%p return_type=%p callee=%p\n",
        (void*)instruction,
        (void*)return_type,
        (void*)callee
    );

    if (!instruction ||
        !ir_instruction_set_callee(
            instruction,
            callee
        ) ||
        !ir_block_append_instruction(
            builder->current_block,
            instruction
        )) {
        return NULL;
    }

    return instruction;
}

/* =====================================================
   Local variable assignment
   ===================================================== */

static bool ir_builder_build_local_assignment(
    IRBuilder* builder,
    const AstExpr* expression
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !expression ||
        expression->kind != AST_EXPR_ASSIGN) {
        return false;
    }

    bool is_compound =
        expression->binary.op == AST_OP_ADD_ASSIGN ||
        expression->binary.op == AST_OP_SUB_ASSIGN ||
        expression->binary.op == AST_OP_MUL_ASSIGN ||
        expression->binary.op == AST_OP_DIV_ASSIGN;

    if (expression->binary.op != AST_OP_ASSIGN && !is_compound) {
        return false;
    }

    const AstExpr* target = expression->binary.left;
    const AstExpr* source = expression->binary.right;

    if (!target || !source) {
        return false;
    }

    const SemanticExpressionInfo* target_info =
        semantic_model_get_expression_info(
            builder->semantic_model,
            target
        );

    if (!target_info ||
        !target_info->type) {
        return false;
    }

    if ((target->kind == AST_EXPR_MEMBER ||
         target->kind == AST_EXPR_INDEX ||
         (target->kind == AST_EXPR_UNARY &&
          target->unary.op == AST_OP_DEREFERENCE)) &&
        (!target_info->is_lvalue ||
         !target_info->is_mutable)) {
        return false;
    }

    /*
     * Preserve the existing restriction on identifier assignments.
     */
    if (target->kind == AST_EXPR_IDENTIFIER) {
        SemanticSymbol* symbol =
            semantic_model_resolve_identifier(
                builder->semantic_model,
                target
            );

        if (!symbol ||
            symbol->kind != SEMANTIC_SYMBOL_VARIABLE ||
            !symbol->is_mutable) {
            return false;
        }
    } else if (target->kind != AST_EXPR_MEMBER &&
               target->kind != AST_EXPR_INDEX &&
               !(target->kind == AST_EXPR_UNARY &&
                 target->unary.op == AST_OP_DEREFERENCE)) {
        return false;
    }

    /*
     * Resolve the target address.
     */
    IRValue* target_address =
        ir_builder_build_lvalue_address(
            builder,
            target
        );

    if (!target_address ||
        !target_address->type ||
        target_address->type->kind != IR_TYPE_POINTER ||
        !target_address->type->element_type) {
        return false;
    }

    /*
     * Build the right-hand expression.
     */
    IRValue* value =
        ir_builder_build_integer_constant(
            builder,
            source
        );

    if (!value ||
        !value->type ||
        value->type != target_address->type->element_type) {

        fprintf(
            stderr,
            "[IR DEREFERENCE STORE DEBUG] "
            "value=%p value_type=%p value_kind=%d "
            "address=%p address_type=%p element_type=%p "
            "element_kind=%d\n",
            (void*)value,
            value ? (void*)value->type : NULL,
            (value && value->type)
                ? (int)value->type->kind
                : -1,
            (void*)target_address,
            (void*)target_address->type,
            (void*)target_address->type->element_type,
            target_address->type->element_type
                ? (int)target_address->type->element_type->kind
                : -1
        );

        return false;
    }

    /*
     * Compute final value (handle +=, -=, *=, /=).
     */
    IRValue* final_value = value;

    if (is_compound) {
        IRValue* load_operands[] = {
            target_address
        };

        IRInstruction* current_val =
            ir_instruction_new(
                builder->current_function,
                IR_OP_LOAD,
                target_address->type->element_type,
                load_operands,
                1,
                (IRLocation){1, 1}
            );

        if (!current_val ||
            !ir_block_append_instruction(
                builder->current_block,
                current_val
            )) {
            return false;
        }

        IROpcode arith_op = IR_OP_ADD;

        if (expression->binary.op == AST_OP_SUB_ASSIGN) {
            arith_op = IR_OP_SUB;
        } else if (expression->binary.op == AST_OP_MUL_ASSIGN) {
            arith_op = IR_OP_MUL;
        } else if (expression->binary.op == AST_OP_DIV_ASSIGN) {
            arith_op = IR_OP_DIV;
        }

        IRValue* math_operands[] = {
            current_val->result,
            value
        };

        IRInstruction* math_inst =
            ir_instruction_new(
                builder->current_function,
                arith_op,
                target_address->type->element_type,
                math_operands,
                2,
                (IRLocation){1, 1}
            );

        if (!math_inst ||
            !ir_block_append_instruction(
                builder->current_block,
                math_inst
            )) {
            return false;
        }

        final_value = math_inst->result;
    }

    /*
     * Store the new value.
     */
    IRValue* operands[] = {
        target_address,
        final_value
    };

    IRInstruction* store =
        ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            operands,
            2,
            (IRLocation){1, 1}
        );

    if (!store ||
        !ir_block_append_instruction(
            builder->current_block,
            store
        )) {
        return false;
    }

    return true;
}


/* =====================================================
   Local variable construction
   ===================================================== */

static bool ir_builder_build_array_initializer(
    IRBuilder* builder,
    IRValue* array_address,
    IRType* array_type,
    const AstExpr* initializer
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !array_address ||
        !array_address->type ||
        array_address->type->kind != IR_TYPE_POINTER ||
        array_address->type->element_type != array_type ||
        !array_type ||
        array_type->kind != IR_TYPE_ARRAY ||
        !array_type->element_type ||
        array_type->array_size == 0 ||
        !initializer ||
        initializer->kind != AST_EXPR_ARRAY ||
        initializer->array.element_count != array_type->array_size ||
        !initializer->array.elements) {
        return false;
    }

    IRType* index_type =
        ir_type_get_primitive(
            builder->module,
            IR_TYPE_I64
        );

    if (!index_type) {
        return false;
    }

    IRType* element_type = array_type->element_type;

    IRType* element_pointer_type =
        ir_type_new_pointer(
            builder->module,
            element_type
        );

    if (!element_pointer_type) {
        return false;
    }

    for (size_t i = 0;
         i < initializer->array.element_count;
         i++) {

        const AstExpr* element_expression =
            initializer->array.elements[i];

        if (!element_expression) {
            return false;
        }

        /*
         * Create the constant array index.
         */
        IRInstruction* index_constant =
            ir_instruction_new(
                builder->current_function,
                IR_OP_CONSTANT,
                index_type,
                NULL,
                0,
                (IRLocation){1, 1}
            );

        if (!index_constant ||
            !ir_instruction_set_signed_constant(
                index_constant,
                (int64_t)i
            ) ||
            !ir_block_append_instruction(
                builder->current_block,
                index_constant
            )) {
            return false;
        }

        /*
         * Calculate the element address.
         */
        IRValue* gep_operands[] = {
            array_address,
            index_constant->result
        };

        IRInstruction* element_address =
            ir_instruction_new(
                builder->current_function,
                IR_OP_GET_ELEMENT_PTR,
                element_pointer_type,
                gep_operands,
                2,
                (IRLocation){1, 1}
            );

        if (!element_address ||
            !ir_block_append_instruction(
                builder->current_block,
                element_address
            )) {
            return false;
        }

        /*
         * Initialize nested arrays recursively.
         */
        if (element_type->kind == IR_TYPE_ARRAY) {
            if (!ir_builder_build_array_initializer(
                    builder,
                    element_address->result,
                    element_type,
                    element_expression
                )) {
                return false;
            }

            continue;
        }

        /*
         * Build scalar element value.
         */
        IRValue* value =
            ir_builder_build_integer_constant(
                builder,
                element_expression
            );

        if (!value ||
            !value->type ||
            value->type != element_type) {
            return false;
        }

        /*
         * Store the element.
         */
        IRValue* store_operands[] = {
            element_address->result,
            value
        };

        IRInstruction* store =
            ir_instruction_new(
                builder->current_function,
                IR_OP_STORE,
                NULL,
                store_operands,
                2,
                (IRLocation){1, 1}
            );

        if (!store ||
            !ir_block_append_instruction(
                builder->current_block,
                store
            )) {
            return false;
        }
    }

    return true;
}

static bool ir_builder_build_struct_initializer(
    IRBuilder* builder,
    IRValue* structure_address,
    IRType* structure_type,
    const AstExpr* initializer
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !structure_address ||
        !structure_address->type ||
        structure_address->type->kind != IR_TYPE_POINTER ||
        structure_address->type->element_type != structure_type ||
        !structure_type ||
        structure_type->kind != IR_TYPE_STRUCT ||
        !initializer ||
        initializer->kind != AST_EXPR_STRUCT_INIT) {
        return false;
    }

    size_t field_index = 0;

    for (IRTypeField* ir_field = structure_type->fields;
         ir_field;
         ir_field = ir_field->next, field_index++) {

        if (!ir_field->name || !ir_field->type) {
            return false;
        }

        const AstStructInitField* initializer_field =
            initializer->struct_init.fields;

        while (initializer_field) {
            if (initializer_field->name &&
                strcmp(
                    initializer_field->name,
                    ir_field->name
                ) == 0) {
                break;
            }

            initializer_field = initializer_field->next;
        }

        if (!initializer_field ||
            !initializer_field->value) {
            return false;
        }

        /*
         * Create pointer type for the selected field.
         */
        IRType* field_pointer_type =
            ir_type_new_pointer(
                builder->module,
                ir_field->type
            );

        if (!field_pointer_type) {
            return false;
        }

        /*
         * Calculate the field address.
         */
        IRValue* gep_operands[] = {
            structure_address
        };

        IRInstruction* field_address =
            ir_instruction_new(
                builder->current_function,
                IR_OP_GET_ELEMENT_PTR,
                field_pointer_type,
                gep_operands,
                1,
                (IRLocation){1, 1}
            );

        if (!field_address) {
            return false;
        }

        field_address->field_index = field_index;

        if (!ir_block_append_instruction(
                builder->current_block,
                field_address
            )) {
            return false;
        }

        /*
         * Build the initializer expression.
         */
        IRValue* field_value =
            ir_builder_build_integer_constant(
                builder,
                initializer_field->value
            );

        fprintf(
            stderr,
            "[STRUCT INIT DEBUG] field=%s "
            "value=%p value_type=%p value_kind=%d "
            "field_type=%p field_kind=%d\n",
            ir_field->name,
            (void*)field_value,
            field_value ? (void*)field_value->type : NULL,
            field_value && field_value->type
                ? (int)field_value->type->kind : -1,
            (void*)ir_field->type,
            ir_field->type
                ? (int)ir_field->type->kind : -1
        );

        if (!field_value ||
            !field_value->type ||
            field_value->type != ir_field->type) {
            return false;
        }

        /*
         * Store the field value.
         */
        IRValue* store_operands[] = {
            field_address->result,
            field_value
        };

        IRInstruction* store =
            ir_instruction_new(
                builder->current_function,
                IR_OP_STORE,
                NULL,
                store_operands,
                2,
                (IRLocation){1, 1}
            );

        if (!store ||
            !ir_block_append_instruction(
                builder->current_block,
                store
            )) {
            return false;
        }
    }

    return true;
}

static bool ir_builder_build_local_variable(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder ||
        !builder->current_function ||
        !builder->current_block ||
        !statement ||
        !scope ||
        (statement->kind != AST_STMT_LET &&
         statement->kind != AST_STMT_CONST) ||
        !statement->variable.name) {
        return false;
    }

    SemanticSymbol* symbol =
        semantic_model_lookup_symbol(
            scope,
            statement->variable.name
        );

    if (!symbol ||
        symbol->declaration != statement ||
        (symbol->kind != SEMANTIC_SYMBOL_VARIABLE &&
         symbol->kind != SEMANTIC_SYMBOL_CONSTANT) ||
        !symbol->type) {
        return false;
    }

    bool is_bool =
        symbol->type->kind == SEMANTIC_TYPE_BOOL;

    bool is_char =
        symbol->type->kind == SEMANTIC_TYPE_CHAR;
    
    bool is_string =
        symbol->type->kind == SEMANTIC_TYPE_STRING;

    bool is_enum =
        symbol->type->kind == SEMANTIC_TYPE_ENUM;

    bool is_signed_integer =
        symbol->type->kind == SEMANTIC_TYPE_INTEGER &&
        symbol->type->is_signed;

    bool is_unsigned_integer =
        symbol->type->kind == SEMANTIC_TYPE_INTEGER &&
        !symbol->type->is_signed;

    bool is_float =
        symbol->type->kind == SEMANTIC_TYPE_FLOAT;

    bool is_struct =
        symbol->type->kind == SEMANTIC_TYPE_STRUCT;

    bool is_array =
        symbol->type->kind == SEMANTIC_TYPE_ARRAY;

    bool is_pointer =
        symbol->type->kind == SEMANTIC_TYPE_POINTER;

    if (!is_bool &&
        !is_char &&
        !is_string &&
        !is_enum &&       
        !is_signed_integer &&
        !is_unsigned_integer &&
        !is_float &&
        !is_struct &&
        !is_array &&
        !is_pointer) {
        return false;
    }

    if (is_array &&
        (!symbol->type->element_type ||
         symbol->type->array_size == 0)) {
        return false;
    }

    IRType* value_type = ir_builder_get_type(
        builder,
        symbol->type
    );

    if (!value_type ||
        (is_bool && value_type->kind != IR_TYPE_BOOL) ||
        (is_char && value_type->kind != IR_TYPE_CHAR) ||
        (is_string && value_type->kind != IR_TYPE_STRING) ||
        (is_enum && value_type->kind != IR_TYPE_I32) ||
        (is_signed_integer &&
         (value_type->kind < IR_TYPE_I8 ||
          value_type->kind > IR_TYPE_I64)) ||
        (is_unsigned_integer &&
         (value_type->kind < IR_TYPE_U8 ||
          value_type->kind > IR_TYPE_U64)) ||
        (is_float &&
         value_type->kind != IR_TYPE_F32 &&
         value_type->kind != IR_TYPE_F64) ||
        (is_struct && value_type->kind != IR_TYPE_STRUCT) ||
        (is_array && value_type->kind != IR_TYPE_ARRAY) ||
        (is_pointer && value_type->kind != IR_TYPE_POINTER)) {
        return false;
    }

    IRValue* initial_value = NULL;

    /*
     * Create pointer type for the local variable.
     */
    IRType* pointer_type = ir_type_new_pointer(
        builder->module,
        value_type
    );

    if (!pointer_type) {
        return false;
    }

    /*
     * Allocate local storage.
     */
    IRInstruction* allocation = ir_instruction_new(
        builder->current_function,
        IR_OP_ALLOCA,
        pointer_type,
        NULL,
        0,
        (IRLocation){1, 1}
    );

    if (!allocation ||
        !ir_block_append_instruction(
            builder->current_block,
            allocation
        )) {
        return false;
    }

    /*
     * Build initializer when present.
     */
    if (statement->variable.initializer) {

        if (is_array) {
            if (statement->variable.initializer->kind !=
                AST_EXPR_ARRAY) {
                return false;
            }

            if (!ir_builder_build_array_initializer(
                    builder,
                    allocation->result,
                    value_type,
                    statement->variable.initializer
                )) {
                return false;
            }

        } else if (is_struct) {
            if (statement->variable.initializer->kind ==
                AST_EXPR_STRUCT_INIT) {
                if (!ir_builder_build_struct_initializer(
                        builder,
                        allocation->result,
                        value_type,
                        statement->variable.initializer
                    )) {
                    return false;
                }
            } else {
                initial_value =
                    ir_builder_build_integer_constant(
                        builder,
                        statement->variable.initializer
                    );

                if (!initial_value ||
                    initial_value->type != value_type) {
                    return false;
                }

                IRValue* operands[] = {
                    allocation->result,
                    initial_value
                };

                IRInstruction* store =
                    ir_instruction_new(
                        builder->current_function,
                        IR_OP_STORE,
                        NULL,
                        operands,
                        2,
                        (IRLocation){1, 1}
                    );

                if (!store ||
                    !ir_block_append_instruction(
                        builder->current_block,
                        store
                    )) {
                    return false;
                }
            }
        } else {
            initial_value =
                ir_builder_build_integer_constant(
                    builder,
                    statement->variable.initializer
                );

            if (!initial_value ||
                initial_value->type != value_type) {

                fprintf(
                    stderr,
                    "[IR LOCAL TRACE] initializer=%p value_type=%p actual_type=%p\n",
                    (void*)initial_value,
                    (void*)value_type,
                    initial_value
                        ? (void*)initial_value->type
                        : NULL
                );

                return false;
            }
            /*
             * Store initial scalar value.
             */
            IRValue* operands[] = {
                allocation->result,
                initial_value
            };

            IRInstruction* store =
                ir_instruction_new(
                    builder->current_function,
                    IR_OP_STORE,
                    NULL,
                    operands,
                    2,
                    (IRLocation){1, 1}
                );

            if (!store ||
                !ir_block_append_instruction(
                    builder->current_block,
                    store
                )) {
                return false;
            }
        }
    }

    /*
     * Register local storage.
     */
    return ir_builder_register_local(
        builder,
        symbol,
        allocation->result
    );
}

/* =====================================================
   Local scope restoration
   ===================================================== */

static void ir_builder_restore_locals(
    IRBuilder* builder,
    IRBuilderLocal* checkpoint
) {
    if (!builder) {
        return;
    }

    while (builder->locals != checkpoint) {
        IRBuilderLocal* local = builder->locals;

        if (!local) {
            return;
        }

        builder->locals = local->next;
        free(local);
    }
}


static bool ir_builder_build_match_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
);

static bool ir_builder_build_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
);

static bool ir_builder_build_if_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder ||
        !statement ||
        statement->kind != AST_STMT_IF ||
        !scope ||
        !builder->current_function ||
        !builder->current_block ||
        !statement->if_stmt.condition ||
        !statement->if_stmt.then_branch) {
        return false;
    }

    /*
     * Build and validate the condition.
     */
    IRValue* condition =
        ir_builder_build_integer_constant(
            builder,
            statement->if_stmt.condition
        );

    if (!condition ||
        !condition->type ||
        condition->type->kind != IR_TYPE_BOOL) {
        return false;
    }

    /*
     * Generate unique block names.
     */
    unsigned int base_id =
        builder->current_function->next_block_id;

    char then_name[64];
    char else_name[64];
    char merge_name[64];

    snprintf(
        then_name,
        sizeof(then_name),
        "if.then.%u",
        base_id
    );

    snprintf(
        else_name,
        sizeof(else_name),
        "if.else.%u",
        base_id + 1
    );

    snprintf(
        merge_name,
        sizeof(merge_name),
        "if.merge.%u",
        base_id + 2
    );

    /*
     * Preserve the block containing the condition.
     */
    IRBasicBlock* condition_block =
        builder->current_block;

    /*
     * Create branch blocks.
     */
    IRBasicBlock* then_block = ir_block_new(
        builder->current_function,
        then_name
    );

    if (!then_block) {
        return false;
    }

    IRBasicBlock* else_block = NULL;
    IRBasicBlock* merge_block = NULL;

    if (statement->if_stmt.else_branch) {
        else_block = ir_block_new(
            builder->current_function,
            else_name
        );

        if (!else_block) {
            return false;
        }
    } else {
        /*
         * Without an else branch, the false path
         * continues directly to the merge block.
         */
        merge_block = ir_block_new(
            builder->current_function,
            merge_name
        );

        if (!merge_block) {
            return false;
        }

        else_block = merge_block;
    }

    /*
     * Connect the condition block to both branches.
     */
    if (!ir_block_set_conditional_branch(
            condition_block,
            condition,
            then_block,
            else_block
        )) {
        return false;
    }

    /*
     * Build the then branch.
     */
    builder->current_block = then_block;

    IRBuilderLocal* then_checkpoint = builder->locals;

    bool then_result = ir_builder_build_statement(
        builder,
        statement->if_stmt.then_branch,
        scope
    );

    bool then_terminated =
        builder->current_block->terminator != NULL;

    IRBasicBlock* then_exit = builder->current_block;

    ir_builder_restore_locals(
        builder,
        then_checkpoint
    );

    if (!then_result) {
        return false;
    }

    /*
     * Build the else branch when present.
     */
    bool else_terminated = false;
    IRBasicBlock* else_exit = NULL;

    if (statement->if_stmt.else_branch) {
        builder->current_block = else_block;

        IRBuilderLocal* else_checkpoint = builder->locals;

        bool else_result = ir_builder_build_statement(
            builder,
            statement->if_stmt.else_branch,
            scope
        );

        else_terminated =
            builder->current_block->terminator != NULL;

        else_exit = builder->current_block;

        ir_builder_restore_locals(
            builder,
            else_checkpoint
        );

        if (!else_result) {
            return false;
        }
    } else {
        /*
         * The false path already reaches merge.
         */
        else_terminated = true;
        else_exit = NULL;
    }

    /*
     * If both explicit branches terminate,
     * there is no continuation block.
     */
    if (statement->if_stmt.else_branch &&
        then_terminated &&
        else_terminated) {

        builder->current_block = else_exit;

        return true;
    }

    /*
     * Create the merge block when at least
     * one branch can continue.
     */
    if (!merge_block) {
        merge_block = ir_block_new(
            builder->current_function,
            merge_name
        );

        if (!merge_block) {
            return false;
        }
    }

    /*
     * Connect the non-terminated then branch.
     */
    if (!then_terminated) {
        if (!ir_block_set_branch(
                then_exit,
                merge_block
            )) {
            return false;
        }
    }

    /*
     * Connect the non-terminated else branch.
     */
    if (statement->if_stmt.else_branch &&
        !else_terminated) {

        if (!ir_block_set_branch(
                else_exit,
                merge_block
            )) {
            return false;
        }
    }

    /*
     * Continue construction from merge.
     */
    builder->current_block = merge_block;

    return true;
}

static bool ir_builder_build_while_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder ||
        !statement ||
        statement->kind != AST_STMT_WHILE ||
        !scope ||
        !builder->current_function ||
        !builder->current_block ||
        !statement->while_stmt.condition ||
        !statement->while_stmt.body) {
        return false;
    }

    /*
     * Generate unique block names.
     */
    size_t base_id =
        builder->current_function->next_block_id;

    char condition_name[64];
    char body_name[64];
    char exit_name[64];

    snprintf(
        condition_name,
        sizeof(condition_name),
        "while.cond.%zu",
        base_id
    );

    snprintf(
        body_name,
        sizeof(body_name),
        "while.body.%zu",
        base_id + 1
    );

    snprintf(
        exit_name,
        sizeof(exit_name),
        "while.exit.%zu",
        base_id + 2
    );

    /*
     * Create loop blocks.
     */
    IRBasicBlock* condition_block = ir_block_new(
        builder->current_function,
        condition_name
    );

    IRBasicBlock* body_block = ir_block_new(
        builder->current_function,
        body_name
    );

    IRBasicBlock* exit_block = ir_block_new(
        builder->current_function,
        exit_name
    );

    if (!condition_block ||
        !body_block ||
        !exit_block) {
        return false;
    }

    /*
     * Enter the loop condition.
     */
    if (!ir_block_set_branch(
            builder->current_block,
            condition_block
        )) {
        return false;
    }

    builder->current_block = condition_block;

    /*
     * Build the loop condition.
     */
    IRValue* condition =
        ir_builder_build_integer_constant(
            builder,
            statement->while_stmt.condition
        );

    if (!condition ||
        !condition->type ||
        condition->type->kind != IR_TYPE_BOOL) {
        return false;
    }

    /*
     * Branch to body or exit.
     */
    if (!ir_block_set_conditional_branch(
            condition_block,
            condition,
            body_block,
            exit_block
        )) {
        return false;
    }

    /*
     * Build loop body.
     */
    builder->current_block = body_block;

    IRBasicBlock* prev_continue = builder->current_loop_continue;
    IRBasicBlock* prev_break = builder->current_loop_break;
    builder->current_loop_continue = condition_block;
    builder->current_loop_break = exit_block;

    IRBuilderLocal* checkpoint = builder->locals;

    bool body_result = ir_builder_build_statement(
        builder,
        statement->while_stmt.body,
        scope
    );

    builder->current_loop_continue = prev_continue;
    builder->current_loop_break = prev_break;

    bool body_terminated =
        builder->current_block->terminator != NULL;

    IRBasicBlock* body_exit = builder->current_block;

    ir_builder_restore_locals(
        builder,
        checkpoint
    );

    if (!body_result) {
        return false;
    }

    /*
     * Repeat the loop when the body can continue.
     */
    if (!body_terminated) {
        if (!ir_block_set_branch(
                body_exit,
                condition_block
            )) {
            return false;
        }
    }

    /*
     * Continue after the loop.
     */
    builder->current_block = exit_block;

    return true;
}

static bool ir_builder_build_for_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder ||
        !statement ||
        statement->kind != AST_STMT_FOR ||
        !scope ||
        !builder->current_function ||
        !builder->current_block ||
        !statement->for_stmt.iterable ||
        !statement->for_stmt.body ||
        !statement->for_stmt.variable) {
        IR_FAIL("Invalid builder or AST_STMT_FOR statement");
    }

    if (statement->for_stmt.iterable->kind == AST_EXPR_RANGE) {
        const AstExpr* range_expr = statement->for_stmt.iterable;

        IRValue* start_val = ir_builder_build_integer_constant(
            builder,
            range_expr->range.start
        );
        IRValue* end_val = ir_builder_build_integer_constant(
            builder,
            range_expr->range.end
        );

        IRType* i64_type = ir_type_get_primitive(builder->module, IR_TYPE_I64);
        IRType* i64_ptr_type = ir_type_new_pointer(builder->module, i64_type);

        if (!start_val || !end_val || !i64_type || !i64_ptr_type) {
            IR_FAIL("Failed to evaluate range bounds in for loop");
        }

        if (start_val->type != i64_type) {
            IRValue* ops[] = { start_val };
            IRInstruction* cast = ir_instruction_new(
                builder->current_function,
                IR_OP_CAST,
                i64_type,
                ops,
                1,
                (IRLocation){1, 1}
            );
            if (!cast || !ir_block_append_instruction(builder->current_block, cast)) {
                IR_FAIL("Failed to cast range start to i64");
            }
            start_val = cast->result;
        }

        if (end_val->type != i64_type) {
            IRValue* ops[] = { end_val };
            IRInstruction* cast = ir_instruction_new(
                builder->current_function,
                IR_OP_CAST,
                i64_type,
                ops,
                1,
                (IRLocation){1, 1}
            );
            if (!cast || !ir_block_append_instruction(builder->current_block, cast)) {
                IR_FAIL("Failed to cast range end to i64");
            }
            end_val = cast->result;
        }

        SemanticScope* loop_scope = semantic_model_get_scope(
            builder->semantic_model,
            statement
        );
        if (!loop_scope) {
            IR_FAIL("Loop scope not found for range for-loop");
        }

        SemanticSymbol* loop_symbol = semantic_model_lookup_symbol(
            loop_scope,
            statement->for_stmt.variable
        );
        if (!loop_symbol) {
            IR_FAIL("Loop variable symbol not found");
        }

        IRInstruction* var_alloc = ir_instruction_new(
            builder->current_function,
            IR_OP_ALLOCA,
            i64_ptr_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );
        if (!var_alloc || !ir_block_append_instruction(builder->current_block, var_alloc)) {
            IR_FAIL("Failed to allocate range loop variable");
        }

        IRValue* init_ops[] = { var_alloc->result, start_val };
        IRInstruction* init_store = ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            init_ops,
            2,
            (IRLocation){1, 1}
        );
        if (!init_store || !ir_block_append_instruction(builder->current_block, init_store)) {
            IR_FAIL("Failed to store initial range value");
        }

        size_t base_id = builder->current_function->next_block_id;
        char cond_name[64], body_name[64], step_name[64], exit_name[64];
        snprintf(cond_name, sizeof(cond_name), "for.range.cond.%zu", base_id);
        snprintf(body_name, sizeof(body_name), "for.range.body.%zu", base_id + 1);
        snprintf(step_name, sizeof(step_name), "for.range.step.%zu", base_id + 2);
        snprintf(exit_name, sizeof(exit_name), "for.range.exit.%zu", base_id + 3);

        IRBasicBlock* cond_block = ir_block_new(builder->current_function, cond_name);
        IRBasicBlock* body_block = ir_block_new(builder->current_function, body_name);
        IRBasicBlock* step_block = ir_block_new(builder->current_function, step_name);
        IRBasicBlock* exit_block = ir_block_new(builder->current_function, exit_name);

        if (!cond_block || !body_block || !step_block || !exit_block) {
            IR_FAIL("Failed to create range loop blocks");
        }

        if (!ir_block_set_branch(builder->current_block, cond_block)) {
            IR_FAIL("Failed to branch to range cond block");
        }

        builder->current_block = cond_block;
        IRValue* load_ops[] = { var_alloc->result };
        IRInstruction* cur_val = ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            i64_type,
            load_ops,
            1,
            (IRLocation){1, 1}
        );
        IRType* bool_type = ir_type_get_primitive(builder->module, IR_TYPE_BOOL);
        if (!cur_val || !bool_type || !ir_block_append_instruction(cond_block, cur_val)) {
            IR_FAIL("Failed to load loop variable in cond");
        }

        IRValue* cmp_ops[] = { cur_val->result, end_val };
        IRInstruction* cmp = ir_instruction_new(
            builder->current_function,
            IR_OP_LESS,
            bool_type,
            cmp_ops,
            2,
            (IRLocation){1, 1}
        );
        if (!cmp ||
            !ir_block_append_instruction(cond_block, cmp) ||
            !ir_block_set_conditional_branch(cond_block, cmp->result, body_block, exit_block)) {
            IR_FAIL("Failed to branch in range cond");
        }

        builder->current_block = body_block;
        IRBuilderLocal* checkpoint = builder->locals;
        if (!ir_builder_register_local(builder, loop_symbol, var_alloc->result)) {
            IR_FAIL("Failed to register range loop variable");
        }

        IRBasicBlock* prev_continue = builder->current_loop_continue;
        IRBasicBlock* prev_break = builder->current_loop_break;
        builder->current_loop_continue = step_block;
        builder->current_loop_break = exit_block;

        bool body_ok = ir_builder_build_statement(builder, statement->for_stmt.body, loop_scope);

        builder->current_loop_continue = prev_continue;
        builder->current_loop_break = prev_break;

        IRBasicBlock* body_exit = builder->current_block;
        bool body_term = body_exit && body_exit->terminator != NULL;
        ir_builder_restore_locals(builder, checkpoint);

        ir_builder_move_block_to_end(builder->current_function, step_block);
        ir_builder_move_block_to_end(builder->current_function, exit_block);

        if (!body_ok) {
            IR_FAIL("Failed to build range loop body");
        }

        if (!body_term) {
            if (!ir_block_set_branch(body_exit, step_block)) {
                IR_FAIL("Failed to branch from range body to step");
            }
        }

        IRInstruction* step_load = ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            i64_type,
            load_ops,
            1,
            (IRLocation){1, 1}
        );
        IRInstruction* one = ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            i64_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );
        if (!step_load || !one ||
            !ir_instruction_set_signed_constant(one, 1) ||
            !ir_block_append_instruction(step_block, step_load) ||
            !ir_block_append_instruction(step_block, one)) {
            IR_FAIL("Failed to prepare step increment");
        }

        IRValue* add_ops[] = { step_load->result, one->result };
        IRInstruction* inc = ir_instruction_new(
            builder->current_function,
            IR_OP_ADD,
            i64_type,
            add_ops,
            2,
            (IRLocation){1, 1}
        );
        if (!inc || !ir_block_append_instruction(step_block, inc)) {
            IR_FAIL("Failed to add 1 in range step");
        }

        IRValue* store_ops[] = { var_alloc->result, inc->result };
        IRInstruction* step_store = ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            store_ops,
            2,
            (IRLocation){1, 1}
        );
        if (!step_store ||
            !ir_block_append_instruction(step_block, step_store) ||
            !ir_block_set_branch(step_block, cond_block)) {
            IR_FAIL("Failed to store step value and loop back");
        }

        builder->current_block = exit_block;
        return true;
    }

    if (statement->for_stmt.iterable->kind != AST_EXPR_IDENTIFIER) {
        IR_FAIL("For iterable is not an identifier");
    }

    SemanticSymbol* iterable_symbol =
        semantic_model_resolve_identifier(
            builder->semantic_model,
            statement->for_stmt.iterable
        );

    if (!iterable_symbol) {
        IR_FAIL("For iterable symbol not resolved");
    }

    if (!iterable_symbol->type ||
        iterable_symbol->type->kind != SEMANTIC_TYPE_ARRAY ||
        !iterable_symbol->type->element_type ||
        iterable_symbol->type->array_size == 0) {
        IR_FAIL("Invalid semantic array type on for iterable");
    }

    IRType* array_type = NULL;
    IRValue* array_pointer_value = NULL;

    if (iterable_symbol->kind == SEMANTIC_SYMBOL_PARAMETER) {
        IRParameter* array_parameter = NULL;

        for (
            IRParameter* parameter = builder->current_function->parameters;
            parameter;
            parameter = parameter->next
        ) {
            if (parameter->name &&
                iterable_symbol->name &&
                strcmp(parameter->name, iterable_symbol->name) == 0) {
                array_parameter = parameter;
                break;
            }
        }

        if (!array_parameter ||
            !array_parameter->value ||
            !array_parameter->value->type ||
            array_parameter->value->type->kind != IR_TYPE_ARRAY) {
            IR_FAIL("Invalid IR array parameter for for loop");
        }

        array_type = array_parameter->value->type;

        IRType* array_pointer_type =
            ir_type_new_pointer(builder->module, array_type);

        if (!array_pointer_type) {
            IR_FAIL("Failed to create array pointer type");
        }

        IRInstruction* array_allocation =
            ir_instruction_new(
                builder->current_function,
                IR_OP_ALLOCA,
                array_pointer_type,
                NULL,
                0,
                (IRLocation){1, 1}
            );

        if (!array_allocation ||
            !ir_block_append_instruction(
                builder->current_block,
                array_allocation
            )) {
            IR_FAIL("Failed to allocate array parameter in entry/current block");
        }

        IRValue* array_store_operands[] = {
            array_allocation->result,
            array_parameter->value
        };

        IRInstruction* array_store =
            ir_instruction_new(
                builder->current_function,
                IR_OP_STORE,
                NULL,
                array_store_operands,
                2,
                (IRLocation){1, 1}
            );

        if (!array_store ||
            !ir_block_append_instruction(
                builder->current_block,
                array_store
            )) {
            IR_FAIL("Failed to store array parameter");
        }

        array_pointer_value = array_allocation->result;
    } else if (iterable_symbol->kind == SEMANTIC_SYMBOL_VARIABLE ||
               iterable_symbol->kind == SEMANTIC_SYMBOL_CONSTANT) {
        IRBuilderLocal* local =
            ir_builder_find_local(builder, iterable_symbol);

        if (!local ||
            !local->address ||
            !local->address->type ||
            local->address->type->kind != IR_TYPE_POINTER ||
            !local->address->type->element_type ||
            local->address->type->element_type->kind != IR_TYPE_ARRAY) {
            IR_FAIL("Local iterable is not a pointer to an IR array");
        }

        array_type = local->address->type->element_type;
        array_pointer_value = local->address;
    } else {
        IR_FAIL("Unsupported iterable symbol kind in for loop");
    }

    IRType* element_type = array_type->element_type;

    if (!element_type ||
        array_type->array_size == 0 ||
        array_type->array_size != iterable_symbol->type->array_size) {
        IR_FAIL("Array size or element type mismatch in for loop");
    }

    SemanticScope* loop_scope =
        semantic_model_get_scope(
            builder->semantic_model,
            statement
        );

    if (!loop_scope) {
        IR_FAIL("Loop scope not found for AST_STMT_FOR");
    }

    SemanticSymbol* loop_symbol =
        semantic_model_lookup_symbol(
            loop_scope,
            statement->for_stmt.variable
        );

    if (!loop_symbol) {
        IR_FAIL("Loop variable symbol not found in loop_scope");
    }

    if (loop_symbol->kind != SEMANTIC_SYMBOL_LOOP_VARIABLE ||
        !loop_symbol->type) {
        IR_FAIL("Invalid loop variable symbol kind or type");
    }

    IRType* loop_value_type =
        ir_builder_get_type(
            builder,
            loop_symbol->type
        );

    if (!loop_value_type ||
        loop_value_type->kind != element_type->kind) {
        IR_FAIL("Loop variable type does not match array element type");
    }

    IRType* index_type =
        ir_type_get_primitive(builder->module, IR_TYPE_I64);

    IRType* index_pointer_type =
        ir_type_new_pointer(builder->module, index_type);

    if (!index_type || !index_pointer_type) {
        IR_FAIL("Failed to create loop index types");
    }

    IRInstruction* index_allocation =
        ir_instruction_new(
            builder->current_function,
            IR_OP_ALLOCA,
            index_pointer_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

    if (!index_allocation ||
        !ir_block_append_instruction(
            builder->current_block,
            index_allocation
        )) {
        IR_FAIL("Failed to allocate loop index");
    }

    IRInstruction* zero =
        ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            index_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

    if (!zero ||
        !ir_instruction_set_signed_constant(zero, 0) ||
        !ir_block_append_instruction(
            builder->current_block,
            zero
        )) {
        IR_FAIL("Failed to create zero index constant");
    }

    IRValue* initial_index_operands[] = {
        index_allocation->result,
        zero->result
    };

    IRInstruction* initial_index_store =
        ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            initial_index_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!initial_index_store ||
        !ir_block_append_instruction(
            builder->current_block,
            initial_index_store
        )) {
        IR_FAIL("Failed to store initial loop index");
    }

    IRType* loop_pointer_type =
        ir_type_new_pointer(builder->module, loop_value_type);

    if (!loop_pointer_type) {
        IR_FAIL("Failed to create loop variable pointer type");
    }

    IRInstruction* loop_allocation =
        ir_instruction_new(
            builder->current_function,
            IR_OP_ALLOCA,
            loop_pointer_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

    if (!loop_allocation ||
        !ir_block_append_instruction(
            builder->current_block,
            loop_allocation
        )) {
        IR_FAIL("Failed to allocate loop variable");
    }

    size_t base_id = builder->current_function->next_block_id;

    char condition_name[64];
    char body_name[64];
    char step_name[64];
    char exit_name[64];

    snprintf(condition_name, sizeof(condition_name), "for.cond.%zu", base_id);
    snprintf(body_name, sizeof(body_name), "for.body.%zu", base_id + 1);
    snprintf(step_name, sizeof(step_name), "for.step.%zu", base_id + 2);
    snprintf(exit_name, sizeof(exit_name), "for.exit.%zu", base_id + 3);

    IRBasicBlock* condition_block =
        ir_block_new(builder->current_function, condition_name);

    IRBasicBlock* body_block =
        ir_block_new(builder->current_function, body_name);

    IRBasicBlock* step_block =
        ir_block_new(builder->current_function, step_name);

    IRBasicBlock* exit_block =
        ir_block_new(builder->current_function, exit_name);

    if (!condition_block || !body_block || !step_block || !exit_block) {
        IR_FAIL("Failed to allocate loop basic blocks");
    }

    if (!ir_block_set_branch(builder->current_block, condition_block)) {
        IR_FAIL("Failed to set branch from current block to for.cond");
    }

    builder->current_block = condition_block;

    IRValue* index_load_operands[] = { index_allocation->result };

    IRInstruction* index_load =
        ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            index_type,
            index_load_operands,
            1,
            (IRLocation){1, 1}
        );

    if (!index_load ||
        !ir_block_append_instruction(condition_block, index_load)) {
        IR_FAIL("Failed to load loop index in for.cond");
    }

    IRInstruction* length =
        ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            index_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

    if (!length ||
        !ir_instruction_set_signed_constant(
            length,
            (int64_t)array_type->array_size
        ) ||
        !ir_block_append_instruction(condition_block, length)) {
        IR_FAIL("Failed to create array length constant in for.cond");
    }

    IRValue* comparison_operands[] = {
        index_load->result,
        length->result
    };

    IRType* bool_type =
        ir_type_get_primitive(builder->module, IR_TYPE_BOOL);

    IRInstruction* comparison =
        ir_instruction_new(
            builder->current_function,
            IR_OP_LESS,
            bool_type,
            comparison_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!comparison ||
        !ir_block_append_instruction(condition_block, comparison) ||
        !ir_block_set_conditional_branch(
            condition_block,
            comparison->result,
            body_block,
            exit_block
        )) {
        IR_FAIL("Failed to build comparison or conditional branch in for.cond");
    }

    builder->current_block = body_block;

    IRType* element_pointer_type =
        ir_type_new_pointer(builder->module, element_type);

    IRValue* element_address_operands[] = {
        array_pointer_value,
        index_load->result
    };

    IRInstruction* element_address =
        ir_instruction_new(
            builder->current_function,
            IR_OP_GET_ELEMENT_PTR,
            element_pointer_type,
            element_address_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!element_address ||
        !ir_block_append_instruction(body_block, element_address)) {
        IR_FAIL("Failed to build GEP for array element in for.body");
    }

    IRValue* element_load_operands[] = { element_address->result };

    IRInstruction* element_load =
        ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            element_type,
            element_load_operands,
            1,
            (IRLocation){1, 1}
        );

    if (!element_load ||
        !ir_block_append_instruction(body_block, element_load)) {
        IR_FAIL("Failed to load array element in for.body");
    }

    IRValue* loop_store_operands[] = {
        loop_allocation->result,
        element_load->result
    };

    IRInstruction* loop_store =
        ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            loop_store_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!loop_store ||
        !ir_block_append_instruction(body_block, loop_store)) {
        IR_FAIL("Failed to store element into loop variable");
    }

    IRBuilderLocal* checkpoint = builder->locals;

    if (!ir_builder_register_local(
            builder,
            loop_symbol,
            loop_allocation->result
        )) {
        IR_FAIL("Failed to register loop variable in builder locals");
    }

    IRBasicBlock* prev_continue = builder->current_loop_continue;
    IRBasicBlock* prev_break = builder->current_loop_break;
    builder->current_loop_continue = step_block;
    builder->current_loop_break = exit_block;

    bool body_result =
        ir_builder_build_statement(
            builder,
            statement->for_stmt.body,
            loop_scope
        );

    builder->current_loop_continue = prev_continue;
    builder->current_loop_break = prev_break;

    IRBasicBlock* body_exit = builder->current_block;
    bool body_terminated = body_exit && body_exit->terminator;

    ir_builder_restore_locals(builder, checkpoint);
    
    ir_builder_move_block_to_end(builder->current_function, step_block);
    ir_builder_move_block_to_end(builder->current_function, exit_block);

    if (!body_result) {
        IR_FAIL("Failed to build for loop body statement");
    }

    if (!body_terminated) {
        if (!ir_block_set_branch(body_exit, step_block)) {
            IR_FAIL("Failed to branch from for.body to for.step");
        }
    }

    IRValue* current_index_operands[] = { index_allocation->result };

    IRInstruction* current_index =
        ir_instruction_new(
            builder->current_function,
            IR_OP_LOAD,
            index_type,
            current_index_operands,
            1,
            (IRLocation){1, 1}
        );

    IRInstruction* one =
        ir_instruction_new(
            builder->current_function,
            IR_OP_CONSTANT,
            index_type,
            NULL,
            0,
            (IRLocation){1, 1}
        );

    if (!current_index ||
        !one ||
        !ir_instruction_set_signed_constant(one, 1) ||
        !ir_block_append_instruction(step_block, current_index) ||
        !ir_block_append_instruction(step_block, one)) {
        IR_FAIL("Failed to load index or constant 1 for increment");
    }

    IRValue* increment_operands[] = {
        current_index->result,
        one->result
    };

    IRInstruction* increment =
        ir_instruction_new(
            builder->current_function,
            IR_OP_ADD,
            index_type,
            increment_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!increment ||
        !ir_block_append_instruction(step_block, increment)) {
        IR_FAIL("Failed to add 1 to loop index");
    }

    IRValue* update_operands[] = {
        index_allocation->result,
        increment->result
    };

    IRInstruction* update =
        ir_instruction_new(
            builder->current_function,
            IR_OP_STORE,
            NULL,
            update_operands,
            2,
            (IRLocation){1, 1}
        );

    if (!update ||
        !ir_block_append_instruction(step_block, update) ||
        !ir_block_set_branch(step_block, condition_block)) {
        IR_FAIL("Failed to store incremented index or branch back to for.cond");
    }

    builder->current_block = exit_block;


    return true;
}

/* =====================================================
   Statement construction
   ===================================================== */

static bool ir_builder_build_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder ||
        !statement ||
        !scope ||
        !builder->current_block) {
        return false;
    }

    if (builder->current_block->terminator) {
        return false;
    }

    if (statement->kind == AST_STMT_LET ||
        statement->kind == AST_STMT_CONST) {

        return ir_builder_build_local_variable(
            builder,
            statement,
            scope
        );
    }

    if (statement->kind == AST_STMT_EXPRESSION) {
        const AstExpr* expression =
            statement->expression_stmt.expression;

        if (!expression) {
            return false;
        }

        if (expression->kind == AST_EXPR_ASSIGN) {
            return ir_builder_build_local_assignment(
                builder,
                expression
            );
        }

        if (expression->kind == AST_EXPR_CALL) {
            IRInstruction* call =
                ir_builder_build_call(
                    builder,
                    expression
                );

            return call != NULL;
        }

        return false;
    }

    if (statement->kind == AST_STMT_IF) {
        return ir_builder_build_if_statement(
            builder,
            statement,
            scope
        );
    }

    if (statement->kind == AST_STMT_WHILE) {
        return ir_builder_build_while_statement(
            builder,
            statement,
            scope
        );
    }

    if (statement->kind == AST_STMT_FOR) {
        return ir_builder_build_for_statement(
            builder,
            statement,
            scope
        );
    }

    if (statement->kind == AST_STMT_BLOCK) {
        SemanticScope* nested_scope =
            semantic_model_get_scope(
                builder->semantic_model,
                statement
            );

        if (!nested_scope) {
            return false;
        }

        IRBuilderLocal* checkpoint = builder->locals;

        bool result = true;

        for (
            const AstStmtList* item =
                statement->block.statements;
            item;
            item = item->next
        ) {
            if (!item->statement ||
                !ir_builder_build_statement(
                    builder,
                    item->statement,
                    nested_scope
                )) {
                result = false;
                break;
            }

            if (builder->current_block->terminator &&
                item->next) {
                result = false;
                break;
            }
        }

        ir_builder_restore_locals(
            builder,
            checkpoint
        );

        return result;
    }

    if (statement->kind == AST_STMT_RETURN) {
        const AstExpr* expression =
            statement->return_stmt.value;

        if (!builder->current_function->return_type) {
            return false;
        }

        if (builder->current_function->return_type->kind ==
            IR_TYPE_VOID) {
            if (expression) {
                return false;
            }

            return ir_block_set_return(
                builder->current_block,
                NULL
            );
        }

        if (!expression) {
            return false;
        }

        const SemanticExpressionInfo* expression_info =
            semantic_model_get_expression_info(
                builder->semantic_model,
                expression
            );

        if (!expression_info) {
            return false;
        }

        if (!expression_info->type) {
            return false;
        }

        IRValue* value = NULL;

        if (expression->kind == AST_EXPR_CALL) {

            IRInstruction* call =
                ir_builder_build_call(
                    builder,
                    expression
                );

            if (!call) {

                fprintf(
                    stderr,
                    "[IR DEBUG] Failed to build call expression in return.\n"
                );

                return false;
            }

            value = call->result;

            if (!value) {

                fprintf(
                    stderr,
                    "[IR DEBUG] Call instruction has no result.\n"
                );

                return false;
            }

        } else {

            value =
                ir_builder_build_integer_constant(
                    builder,
                    expression
                );
        }

        if (!value ||
            value->type !=
                builder->current_function->return_type) {

            fprintf(
                stderr,
                "[RETURN TYPE DEBUG] value=%p value_type=%p "
                "expected_type=%p value_kind=%d expected_kind=%d\n",
                (void*)value,
                value ? (void*)value->type : NULL,
                (void*)builder->current_function->return_type,
                value && value->type
                    ? (int)value->type->kind : -1,
                builder->current_function->return_type
                    ? (int)builder->current_function->return_type->kind : -1
            );

            fprintf(
                stderr,
                "[IR DEBUG] Return type mismatch in function: %s\n",
                builder->current_function->name
            );

            return false;
        }

        return ir_block_set_return(
            builder->current_block,
            value
        );
    }

    if (statement->kind == AST_STMT_UNSAFE) {
        return ir_builder_build_statement(
            builder,
            statement->unsafe_stmt.body,
            scope
        );
    }

    if (statement->kind == AST_STMT_MATCH) {
        return ir_builder_build_match_statement(
            builder,
            statement,
            scope
        );
    }

    if (statement->kind == AST_STMT_BREAK) {
        if (!builder->current_loop_break) {
            return false;
        }
        return ir_block_set_branch(
            builder->current_block,
            builder->current_loop_break
        );
    }

    if (statement->kind == AST_STMT_CONTINUE) {
        if (!builder->current_loop_continue) {
            return false;
        }
        return ir_block_set_branch(
            builder->current_block,
            builder->current_loop_continue
        );
    }

    return false;
}

/* =====================================================
   Match Statement construction
   ===================================================== */

static bool ir_builder_build_match_statement(
    IRBuilder* builder,
    const AstStmt* statement,
    const SemanticScope* scope
) {
    if (!builder || !statement || statement->kind != AST_STMT_MATCH ||
        !scope || !builder->current_function || !builder->current_block ||
        !statement->match_stmt.value) {
        return false;
    }

    IRValue* match_val = ir_builder_build_integer_constant(
        builder,
        statement->match_stmt.value
    );
    if (!match_val) return false;

    size_t base_id = builder->current_function->next_block_id;
    char merge_name[64];
    snprintf(merge_name, sizeof(merge_name), "match.merge.%zu", base_id);

    IRBasicBlock* merge_block = ir_block_new(builder->current_function, merge_name);
    if (!merge_block) return false;

    bool any_fallthrough = false;
    size_t arm_index = 0;

    for (const AstMatchArm* arm = statement->match_stmt.arms;
         arm;
         arm = arm->next, arm_index++) {

        SemanticScope* arm_scope = semantic_model_get_match_arm_scope(
            builder->semantic_model,
            arm
        );
        if (!arm_scope) arm_scope = (SemanticScope*)scope;

        char arm_name[64];
        snprintf(arm_name, sizeof(arm_name), "match.arm.%zu.%zu", base_id, arm_index);
        IRBasicBlock* arm_block = ir_block_new(builder->current_function, arm_name);
        if (!arm_block) return false;

        IRBasicBlock* next_check_block = NULL;

        if (arm->is_wildcard || !arm->next) {
            if (!arm->is_wildcard) {
                char next_name[64];
                snprintf(next_name, sizeof(next_name), "match.next.%zu.%zu", base_id, arm_index);
                next_check_block = ir_block_new(builder->current_function, next_name);
                if (!next_check_block) return false;

                IRValue* pattern_val = ir_builder_build_integer_constant(builder, arm->pattern);
                if (!pattern_val || pattern_val->type != match_val->type) return false;

                IRType* bool_type = ir_type_get_primitive(builder->module, IR_TYPE_BOOL);
                IRValue* cmp_ops[] = { match_val, pattern_val };
                IRInstruction* cmp = ir_instruction_new(
                    builder->current_function,
                    IR_OP_EQUAL,
                    bool_type,
                    cmp_ops,
                    2,
                    (IRLocation){1, 1}
                );
                if (!cmp ||
                    !ir_block_append_instruction(builder->current_block, cmp) ||
                    !ir_block_set_conditional_branch(
                        builder->current_block,
                        cmp->result,
                        arm_block,
                        next_check_block
                    )) {
                    return false;
                }
            } else {
                if (!ir_block_set_branch(builder->current_block, arm_block)) {
                    return false;
                }
            }
        } else {
            char next_name[64];
            snprintf(next_name, sizeof(next_name), "match.next.%zu.%zu", base_id, arm_index);
            next_check_block = ir_block_new(builder->current_function, next_name);
            if (!next_check_block) return false;

            IRValue* pattern_val = ir_builder_build_integer_constant(builder, arm->pattern);
            if (!pattern_val || pattern_val->type != match_val->type) return false;

            IRType* bool_type = ir_type_get_primitive(builder->module, IR_TYPE_BOOL);
            IRValue* cmp_ops[] = { match_val, pattern_val };
            IRInstruction* cmp = ir_instruction_new(
                builder->current_function,
                IR_OP_EQUAL,
                bool_type,
                cmp_ops,
                2,
                (IRLocation){1, 1}
            );
            if (!cmp ||
                !ir_block_append_instruction(builder->current_block, cmp) ||
                !ir_block_set_conditional_branch(
                    builder->current_block,
                    cmp->result,
                    arm_block,
                    next_check_block
                )) {
                return false;
            }
        }

        builder->current_block = arm_block;
        IRBuilderLocal* checkpoint = builder->locals;

        bool ok = ir_builder_build_statement(builder, arm->body, arm_scope);
        IRBasicBlock* arm_exit = builder->current_block;
        bool terminated = arm_exit && arm_exit->terminator != NULL;

        ir_builder_restore_locals(builder, checkpoint);

        
        if (!ok) return false;

        if (!terminated) {
            any_fallthrough = true;
            if (!ir_block_set_branch(arm_exit, merge_block)) {
                return false;
            }
        }

        if (next_check_block) {
            builder->current_block = next_check_block;
            if (!arm->next) {
                any_fallthrough = true;
                if (!ir_block_set_branch(next_check_block, merge_block)) {
                    return false;
                }
            }
        } else {
            break;
        }
    }

    if (!any_fallthrough) {
        if (!ir_block_set_unreachable(merge_block)) {
            return false;
        }
    }

    builder->current_block = merge_block;
    return true;
}


/* =====================================================
   Block construction
   ===================================================== */

static bool ir_builder_build_block(
    IRBuilder* builder,
    const AstStmt* block,
    const SemanticScope* scope
) {
    if (!builder ||
        !block ||
        block->kind != AST_STMT_BLOCK ||
        !scope) {
        return false;
    }

    for (
        const AstStmtList* item = block->block.statements;
        item;
        item = item->next
    ) {
        if (!item->statement) {
            return false;
        }

        if (!ir_builder_build_statement(
                builder,
                item->statement,
                scope
            )) {

            return false;
        }

        if (builder->current_block->terminator &&
            item->next) {
            return false;
        }
    }

    return true;
}

/* =====================================================
   Function body construction
   ===================================================== */

bool ir_builder_build_function_bodies(
    IRBuilder* builder
) {
    if (!builder ||
        !builder->module ||
        !builder->semantic_model ||
        !builder->function_entries_built ||
        builder->function_bodies_built) {
        return false;
    }

    for (
        const SemanticFunction* function =
            builder->semantic_model->functions;
        function;
        function = function->next
    ) {
        if (!function->declaration) {
            return false;
        }

        if (!function->declaration->body) {
            continue;
        }

        const AstStmt* body =
            function->declaration->body;

        if (body->kind != AST_STMT_BLOCK) {
            return false;
        }

        IRFunction* ir_function = NULL;

        for (
            IRFunction* current = builder->module->functions;
            current;
            current = current->next
        ) {
            if (current->name &&
                function->name &&
                strcmp(current->name, function->name) == 0) {
                ir_function = current;
                break;
            }
        }

        if (!ir_function ||
            ir_function->is_external ||
            !ir_function->first_block ||
            ir_function->first_block != ir_function->last_block ||
            ir_function->first_block->terminator) {
            return false;
        }

        SemanticScope* root_scope = NULL;

        if (body->block.statements) {
            root_scope = semantic_model_get_scope(
                builder->semantic_model,
                body
            );

            if (!root_scope) {
                return false;
            }
        }

        builder->current_function = ir_function;
        builder->current_block = ir_function->first_block;

        ir_builder_clear_locals(builder);

        if (!body->block.statements) {
            if (!ir_function->return_type ||
                ir_function->return_type->kind != IR_TYPE_VOID) {
                return false;
            }

            if (!ir_block_set_return(
                    builder->current_block,
                    NULL
                )) {
                return false;
            }

            continue;
        }

        if (!ir_builder_build_block(
                builder,
                body,
                root_scope
            )) {

            fprintf(
                stderr,
                "[IR DEBUG] Failed to build body of function: %s\n",
                function->name ? function->name : "<unknown>"
            );

            return false;
        }

        if (!builder->current_block->terminator) {

            /*
             * Automatically terminate void functions
             * when execution reaches the end of the body.
             */

            if (ir_function->return_type &&
                ir_function->return_type->kind == IR_TYPE_VOID) {

                if (!ir_block_set_return(
                        builder->current_block,
                        NULL
                    )) {
                    return false;
                }

            } else {
                return false;
            }
        }

        ir_builder_clear_locals(builder);
    }

    builder->current_function = NULL;
    builder->current_block = NULL;

    builder->function_bodies_built = true;

    return true;
}