#include "na16_codegen.h"

// TODO this shi sum weird ass hybrid of IR and this target or what not

static bool emit_return(FILE *output, const IRInstruction *inst) {
    if (!inst->data.return_instruction.has_value) {
        fprintf(output, "\t\tret\n");
        return true;
    }

    const IRValue *value = &inst->data.return_instruction.value;


    if (value->kind == IR_VALUE_TEMPORARY) {
        fprintf(output, "\t\tmov r0, %%%llu\n", (uint64_t)value->data.temporary);
    } else {
        fprintf(output, "\t\tmov r0, %llu\n", (uint64_t)value->data.integer_constant);
    }

    fprintf(output, "\t\tret\n");
    return true;
}

static bool emit_value(FILE *output, const IRValue *value) {
    switch (value->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            fprintf(output, "%llu", value->data.integer_constant);
        } return true;
        case IR_VALUE_TEMPORARY: {
            fprintf(output, "%%%llu", value->data.temporary);
        } return true;
        default:
            break;
    }

    return false;
}

static bool emit_instruction(FILE *output, const IRInstruction *inst) {
    switch (inst->kind) {
        case IR_INSTRUCTION_CONSTANT:
            break;
        case IR_INSTRUCTION_LOAD: {
            fprintf(output, "\t\tload ");
            emit_value(output, &inst->data.load_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.address);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_STORE: {
            fprintf(output, "\t\tstore ");
            emit_value(output, &inst->data.store_instruction.address);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.result);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_ALLOCATE: {
            fprintf(output, "\t\talloc ");
            emit_value(output, &inst->data.allocate_instruction.address);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_ADDRESS:
            break;
        case IR_INSTRUCTION_NEGATE: {
            fprintf(output, "\t\tmov ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, "\n");

            fprintf(output, "\t\tneg ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
            break;
        case IR_INSTRUCTION_ADD: {
            fprintf(output, "\t\tadd ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_SUBTRACT: {
            fprintf(output, "\t\tsub ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_MULTIPLY: {
            fprintf(output, "\t\tmul ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_DIVIDE: {
            fprintf(output, "\t\tdiv ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_MODULO:
        case IR_INSTRUCTION_BITWISE_AND:
        case IR_INSTRUCTION_BITWISE_OR:
        case IR_INSTRUCTION_BITWISE_XOR:
        case IR_INSTRUCTION_SHIFT_LEFT:
        case IR_INSTRUCTION_SHIFT_RIGHT:
            break;
        case IR_INSTRUCTION_EQUAL: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\te");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_NOT_EQUAL: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\tne");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_LESS_THAN: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\tlt");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_LESS_EQUAL: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\tlte");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_GREATER_THAN: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\tgt");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_GREATER_EQUAL: {
            fprintf(output, "\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\t\tgte");
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_CAST:
            break;
        case IR_INSTRUCTION_JUMP: {
            fprintf(output, "\t\tjmp ");
            fprintf(output, ".L%d", inst->data.jump_instruction.target);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_BRANCH: {
            fprintf(output, "\t\tj ");
            // emit_value(output, &inst->data.branch_instruction.condition);
            fprintf(output, ".L%d", inst->data.branch_instruction.false_target);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_CALL:
            break;
        case IR_INSTRUCTION_RETURN:
            return emit_return(output, inst);
    }

    return false;
}

static bool emit_basic_block(FILE *output, const IRBasicBlock *block) {
    for (size_t i = 0; i < block->instructions.length; i++) {
        if (!emit_instruction(output, &((IRInstruction *)block->instructions.data)[i])) return false;
    }

    return true;
}

static bool emit_function(FILE *output, const IRFunction *function) {
    if (output == nullptr || function == nullptr) return false;

    fprintf(output, "%s:\n", function->name);

    for (size_t i = 0; i < function->blocks.length; i++) {
        const IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        fprintf(output, "\t.L%d:\n", block->id);
        if (!emit_basic_block(output, block)) return false;
    }

    return true;
}

bool na16_emit_module(FILE *output, const IRModule *module, const TargetInfo *target) {
    if (output == nullptr || module == nullptr || target == nullptr) return false;

    // TODO handle globals and static an all that shi

    fprintf(output, ".section text\n");

    // place all globals
    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        fprintf(output, ".global %s\n", ((IRFunction *)module->IRFunctions.data)[i].name);
    }

    putc('\n', output);
    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        if (!emit_function(output, &((IRFunction *)module->IRFunctions.data)[i])) return false;
        putc('\n', output);
    }

    return !ferror(output);
}
