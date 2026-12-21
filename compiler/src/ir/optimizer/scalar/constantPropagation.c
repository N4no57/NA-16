#include "constantPropagation.h"

// collect constants
// propagate

typedef struct Constant {
    IRValue *result;
    IRValue *constant;
} Constant;

static Constant *get_const(const Vector *constList, const IRValueID c) {
    Constant *constants = constList->data;
    for (size_t i = 0; i < constList->length; i++) {
        Constant *constant = constants + i;

        if (constant->result->data.temporary != c) continue;

        return constant;
    }

    return nullptr;
}

static void prop_check(IRValue *value, const Vector *constList) {
    if (value->kind != IR_VALUE_TEMPORARY) return;
    const Constant *valueEntry = get_const(constList, value->data.temporary);
    if (!valueEntry) return;
    *value = *valueEntry->constant;
}

static void handle_propagation_inst(IRInstruction *inst, const Vector *constList) {
    switch (inst->kind) {
        case IR_INSTRUCTION_LOAD:
        case IR_INSTRUCTION_STORE:
        case IR_INSTRUCTION_ALLOCATE:
        case IR_INSTRUCTION_ADDRESS:
        case IR_INSTRUCTION_NEGATE:
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
            break;
        case IR_INSTRUCTION_ADD:
        case IR_INSTRUCTION_SUBTRACT:
        case IR_INSTRUCTION_MULTIPLY:
        case IR_INSTRUCTION_DIVIDE:
        case IR_INSTRUCTION_MODULO:
        case IR_INSTRUCTION_BITWISE_AND:
        case IR_INSTRUCTION_BITWISE_OR:
        case IR_INSTRUCTION_BITWISE_XOR:
        case IR_INSTRUCTION_SHIFT_LEFT:
        case IR_INSTRUCTION_SHIFT_RIGHT:
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL: {
            prop_check(&inst->data.binary_instruction.lhs, constList);
            prop_check(&inst->data.binary_instruction.rhs, constList);
        } break;
        case IR_INSTRUCTION_CAST:
        case IR_INSTRUCTION_JUMP:
        case IR_INSTRUCTION_BRANCH:
            break;
        case IR_INSTRUCTION_CALL: {

        } break;
        case IR_INSTRUCTION_RETURN: {
            if (!inst->data.return_instruction.has_value) return;
            prop_check(&inst->data.return_instruction.value, constList);
        } break;
        default:
            break;
    }
}

static void propagate(const IRFunction *function, const Vector *constList) {
    const IRBasicBlock *blocks = function->blocks.data;
    for (size_t b = 0; b < function->blocks.length; b++) {
        const IRBasicBlock *block = blocks + b;
        IRInstruction *instructions = block->instructions.data;

        for (size_t i = 0; i < block->instructions.length; i++) {
            IRInstruction *instruction = instructions + i;

            if (instruction->kind == IR_INSTRUCTION_CONSTANT) continue;

            handle_propagation_inst(instruction, constList);
        }
    }
}

static void collect_constants(const IRFunction *function, Vector *constList) {
    const IRBasicBlock *blocks = function->blocks.data;
    for (size_t b = 0; b < function->blocks.length; b++) {
        const IRBasicBlock *block = blocks + b;
        IRInstruction *instructions = block->instructions.data;

        for (size_t i = 0; i < block->instructions.length; i++) {
            IRInstruction *instruction = instructions + i;

            if (instruction->kind != IR_INSTRUCTION_CONSTANT) continue;

            Constant c = {
                .result = &instruction->data.constant_instruction.result,
                .constant = &instruction->data.constant_instruction.value
            };

            vector_push(constList, &c);
        }
    }
}

void constant_propagate_pass(const IRFunction *function) {
    Vector constants = {0};
    vector_init(&constants, sizeof(Constant));

    collect_constants(function, &constants);
    propagate(function, &constants);

    vector_destroy(&constants);
}
