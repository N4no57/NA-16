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