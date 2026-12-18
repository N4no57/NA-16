#include <stdio.h>

#include "irChecker.h"

// for now ima keep it simple and just check if all blocks terminate

static Error function_check(IRFunction *function) {
    bool error = false;

    for (size_t i = 0; i < function->blocks.length; i++) {
        const IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        if (!block->terminated) {
            printf("Block \".%s_L%zu\" did not terminate\n", function->name, i);
            error = true;
        }
    }

    if (error) return ERROR_INTERNAL;

    // loop again and remove all allocs and move to start
    Vector alloc_instructions = {0};
    vector_init(&alloc_instructions, sizeof(IRInstruction));

    for (size_t i = 0; i < function->blocks.length; i++) {
        IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        for (size_t j = 0; j < block->instructions.length;) {
            const IRInstruction *instruction = (IRInstruction *)block->instructions.data + j;
            if (instruction->kind == IR_INSTRUCTION_ALLOCATE) {
                IRInstruction alloc;
                vector_remove(&block->instructions, j, &alloc);
                vector_push(&alloc_instructions, &alloc);
                continue;
            }

            j++;
        }
    }

    size_t alloc_insert = 0;
    IRBasicBlock *alloc_location = function->blocks.data;
    while (alloc_instructions.length != 0) {
        IRInstruction alloc;
        vector_remove(&alloc_instructions, 0,  &alloc);
        vector_insert(&alloc_location->instructions, alloc_insert++, &alloc);
    }

    return ERROR_OK;
}

Error ir_check(IRModule *module) {
    bool error = false;

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        const Error code = function_check((IRFunction *)module->IRFunctions.data + i);
        if (code == ERROR_INTERNAL) error = true;
    }

    if (error) return ERROR_INTERNAL;
    return ERROR_OK;
}