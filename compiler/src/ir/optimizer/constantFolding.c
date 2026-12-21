#include "constantFolding.h"

static bool is_constant(IRValueKind value) {
    return value == IR_VALUE_INTEGER_CONSTANT || value == IR_VALUE_FLOATING_POINT || value == IR_VALUE_POINTER;
}

static bool fold_add(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        case IR_VALUE_FLOATING_POINT: {
            result->data.float_constant = lhs->data.float_constant + rhs->data.float_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_sub(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        case IR_VALUE_FLOATING_POINT: {
            result->data.float_constant = lhs->data.float_constant + rhs->data.float_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_mul(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        case IR_VALUE_FLOATING_POINT: {
            result->data.float_constant = lhs->data.float_constant + rhs->data.float_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_div(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        case IR_VALUE_FLOATING_POINT: {
            result->data.float_constant = lhs->data.float_constant + rhs->data.float_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_mod(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_and(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_or(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_xor(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_shl(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool fold_shr(const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    if (lhs->type->kind != rhs->type->kind) return false;

    switch (lhs->type->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            result->data.integer_constant = lhs->data.integer_constant + rhs->data.integer_constant;
        } return true;
        default:
            return false;
    }
}

static bool perform_operation(const IRInstructionKind op, const IRValue *lhs, const IRValue *rhs, IRValue *result) {
    IRValue res_val = {
        .kind = lhs->kind,
        .type = lhs->type,
    };

    switch (op) {
        case IR_INSTRUCTION_ADD: {
            fold_add(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_SUBTRACT: {
            fold_sub(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_MULTIPLY: {
            fold_mul(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_DIVIDE: {
            fold_div(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_MODULO: {
            fold_mod(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_BITWISE_AND: {
            fold_and(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_BITWISE_OR: {
            fold_or(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_BITWISE_XOR: {
            fold_xor(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_SHIFT_LEFT: {
            fold_shl(lhs, rhs, &res_val);
        } break;
        case IR_INSTRUCTION_SHIFT_RIGHT: {
            fold_shr(lhs, rhs, &res_val);
        } break;
        default:
            return false;
    }

    *result = res_val;
    return true;
}

void constant_fold(IRInstruction *inst) {
    switch (inst->kind) {
        default:
            break;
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
        case IR_INSTRUCTION_SHIFT_RIGHT: {
            if (!is_constant(inst->data.binary_instruction.lhs.kind)) return;
            if (!is_constant(inst->data.binary_instruction.rhs.kind)) return;

            IRValue result = {0};
            perform_operation(inst->kind, &inst->data.binary_instruction.lhs, &inst->data.binary_instruction.rhs, &result);

            // TODO operation
            *inst = (IRInstruction){
                .kind = IR_INSTRUCTION_CONSTANT,
                .source_span = inst->source_span,
                .data.constant_instruction = {
                    .value = result,
                    .result = inst->data.binary_instruction.result,
                }
            };
        }
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL:
            break;
    }
}

void constant_fold_pass(const IRFunction *func) {
    const IRBasicBlock *blocks = func->blocks.data;
    for (size_t b = 0; b < func->blocks.length; b++) {
        IRInstruction *instructions = blocks[b].instructions.data;

        for (size_t i = 0; i < blocks[b].instructions.length; i++) {
            // just constant folding for now
            constant_fold(instructions + i);
        }
    }
}
