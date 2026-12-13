#include "na16_codegen.h"

static bool emit_return(FILE *output, const IRInstruction *inst) {
    if (!inst->data.return_instruction.has_value) {
        fprintf(output, "\tret\n");
        return true;
    }

    const IRValue *value = &inst->data.return_instruction.value;


    if (value->kind == IR_VALUE_TEMPORARY) {
        fprintf(output, "\tmov r0, %%%llu\n", (uint64_t)value->data.temporary);
    } else {
        fprintf(output, "\tmov r0, %llu\n", (uint64_t)value->data.integer_constant);
    }

    fprintf(output, "\tret\n");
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
    }

    return false;
}

static bool emit_instruction(FILE *output, const IRInstruction *inst) {
    switch (inst->kind) {
        case IR_INSTRUCTION_CONSTANT:
            break;
        case IR_INSTRUCTION_LOAD: {
            fprintf(output, "\tload ");
            emit_value(output, &inst->data.load_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.address);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_STORE: {
            fprintf(output, "\tstore ");
            emit_value(output, &inst->data.store_instruction.address);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.result);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_ALLOCATE: {
            fprintf(output, "\talloc ");
            emit_value(output, &inst->data.allocate_instruction.address);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_ADDRESS:
            break;
        case IR_INSTRUCTION_NEGATE: {
            fprintf(output, "\tmov ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, "\n");

            fprintf(output, "\tneg ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
            break;
        case IR_INSTRUCTION_ADD: {
            fprintf(output, "\tadd ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_SUBTRACT: {
            fprintf(output, "\tsub ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_MULTIPLY: {
            fprintf(output, "\tmul ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\n");
        } return true;
        case IR_INSTRUCTION_DIVIDE: {
            fprintf(output, "\tdiv ");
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
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL:
        case IR_INSTRUCTION_CAST:
        case IR_INSTRUCTION_JUMP:
        case IR_INSTRUCTION_BRANCH:
        case IR_INSTRUCTION_CALL:
            break;
        case IR_INSTRUCTION_RETURN:
            return emit_return(output, inst);
    }

    return false;
}

static bool emit_basic_block(FILE *output, const IRFunction *function, const IRBasicBlock *block) {
    for (size_t i = 0; i < block->instructions.length; i++) {
        if (!emit_instruction(output, &((IRInstruction *)block->instructions.data)[i])) return false;
    }

    return true;
}

static bool emit_function(FILE *output, const IRFunction *function) {
    if (output == nullptr || function == nullptr) return false;

    fprintf(output, ".global %s\n", function->name);
    fprintf(output, "%s:\n", function->name);

    for (size_t i = 0; i < function->blocks.length; i++) {
        if (!emit_basic_block(output, function, &((IRBasicBlock *)function->blocks.data)[i])) return false;
    }

    fputc('\n', output);
    return true;
}

bool na16_emit_module(FILE *output, const IRModule *module, const TargetInfo *target) {
    if (output == nullptr || module == nullptr || target == nullptr) return false;

    fprintf(output, ".section text\n");

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        if (!emit_function(output, &((IRFunction *)module->IRFunctions.data)[i])) return false;
    }

    return !ferror(output);
}
