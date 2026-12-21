#include "irOptimizer.h"
#include "constantPropagation.h"

static void function_optimize_pass(IRFunction *func) {
    // this is a single pass
    // the idea is to just do:
    //  - constant folding          (done)
    //  - constant propagation      (TODO)
    //  - dead code elimination     (TODO)

    IRBasicBlock *blocks = func->blocks.data;
    for (size_t b = 0; b < func->blocks.length; b++) {
        IRInstruction *instructions = blocks[b].instructions.data;

        for (size_t i = 0; i < blocks[b].instructions.length; i++) {
            // just constant folding for now
            constant_fold(instructions + i);
        }
    }
}

void ir_optimize(IRModule *module) {
    IRFunction *functions = module->IRFunctions.data;

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        function_optimize_pass(&functions[i]);
    }
}
