#include "deadCodeElimination.h"

// collect get results from operations and store in a list
// if no references to it
// KILL

typedef struct Result {
    IRValueID value;
    size_t inst_id; // this will have to be handled specially
    size_t uses;
} Result;

static Result *get_result(Vector *results, IRValueID value) {

}

static void collect_results(IRFunction *function, Vector *results) {
    const IRBasicBlock *blocks = function->blocks.data;
    for (size_t b = 0; b < function->blocks.length; b++) {
        const IRBasicBlock *block = blocks + b;
        const IRInstruction *instructions = block->instructions.data;

        for (size_t i = 0; i < block->instructions.length; i++) {
            const IRInstruction *instruction = instructions + i;
            Result result = {0};

            switch (instruction->kind) {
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
                default:
                    break;
            }
        }
    }
}

static void collect_uses(IRFunction *function, Vector *results) {
    const IRBasicBlock *blocks = function->blocks.data;
    for (size_t b = 0; b < function->blocks.length; b++) {
        const IRBasicBlock *block = blocks + b;
        const IRInstruction *instructions = block->instructions.data;

        for (size_t i = 0; i < block->instructions.length; i++) {
            const IRInstruction *instruction = instructions + i;

            switch (instruction->kind) {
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
                default:
                    break;
            }
        }
    }
}

void dead_code_elimination_pass(IRFunction* function) {
    Vector results = {0};
    vector_init(&results, sizeof(Result));

    collect_results(function, &results);
    collect_uses(function, &results);

    vector_destroy(&results);
}
