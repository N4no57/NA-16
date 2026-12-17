#include "na16_codegen.h"

// TODO this shi sum weird ass hybrid of IR and this target or what not

// ABI
// RO retval
// R0-R3 args
// R4-R6 callee saved
// R7 scratch

typedef struct GenCTX {
    // struct {
    //
    // } function;

    FILE *output;
} genCTX;

static void leave_function(FILE *output) {
    fprintf(output, "\t\tmov rsp, rbp\n");
    fprintf(output, "\t\tpop rbp\n");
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

static bool emit_return(FILE *output, const IRInstruction *inst) {
    if (!inst->data.return_instruction.has_value) {
        leave_function(output);
        fprintf(output, "\t\tret\n");
        return true;
    }

    const IRValue *value = &inst->data.return_instruction.value;

    fprintf(output, "\t\tmov r0, ");
    emit_value(output, value);
    fprintf(output, "\n");
    leave_function(output);
    fprintf(output, "\t\tret\n");
    return true;
}

static bool emit_instruction(FILE *output, const IRInstruction *inst) {
    switch (inst->kind) {
        case IR_INSTRUCTION_CONSTANT:
        case IR_INSTRUCTION_LOAD:
        case IR_INSTRUCTION_STORE:
        case IR_INSTRUCTION_ALLOCATE:
        case IR_INSTRUCTION_ADDRESS:
        case IR_INSTRUCTION_NEGATE:
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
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
        case IR_INSTRUCTION_GREATER_EQUAL:
        case IR_INSTRUCTION_CAST:
        case IR_INSTRUCTION_JUMP:
        case IR_INSTRUCTION_BRANCH:
        case IR_INSTRUCTION_CALL:
            break;
        case IR_INSTRUCTION_RETURN:
            return emit_return(output, inst);
    }

    return true;
}

static bool emit_basic_block(FILE *output, const IRBasicBlock *block) {
    for (size_t i = 0; i < block->instructions.length; i++) {
        if (!emit_instruction(output, &((IRInstruction *)block->instructions.data)[i])) return false;
    }

    return true;
}

static bool emit_function(FILE *output, const IRFunction *function) {
    if (output == nullptr || function == nullptr) return false;
    // first up is to collect every temporary and add that to a list
    // then track its lifetime
    // finally greedily assign registers because I can

    // calculate stack sub amount
    size_t stack_size = 0;
    {
        IRBasicBlock *block = function->blocks.data;
        const IRInstruction *inst = (IRInstruction *)block->instructions.data;
        while (inst->kind == IR_INSTRUCTION_ALLOCATE) {
            stack_size += 2;
            vector_remove(&block->instructions, 0, nullptr);
        }
    }

    fprintf(output, "%s:\n", function->name);
    {
        const IRBasicBlock *block = (IRBasicBlock *)function->blocks.data;
        fprintf(output, "\t.%s_L%d:\n", function->name, block->id);
        fprintf(output, "\t\tpush rbp\n");
        fprintf(output, "\t\tmov rbp, rsp\n");
        if (stack_size > 0) fprintf(output, "\t\tsub rsp, rsp, %zu\n", stack_size);
        if (!emit_basic_block(output, block)) return false;
    }

    for (size_t i = 1; i < function->blocks.length; i++) {
        const IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        fprintf(output, "\t.%s_L%d:\n", function->name, block->id);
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
