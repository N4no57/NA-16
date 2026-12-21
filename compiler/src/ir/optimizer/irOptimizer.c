#include "irOptimizer.h"
#include "scalar/constantFolding.h"
#include "scalar/constantPropagation.h"
#include "scalar/deadCodeElimination.h"

static void function_scalar_optimize_pass(IRFunction *func) {
    // this is a single pass
    // the idea is to just do:
    //  - constant folding          (done)
    //  - constant propagation      (TODO)
    //  - dead code elimination     (TODO)

    constant_fold_pass(func);
    constant_propagate_pass(func);
    dead_code_elimination_pass(func);
}

void ir_optimize(IRModule *module) {
    IRFunction *functions = module->IRFunctions.data;

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        function_scalar_optimize_pass(&functions[i]);
    }
}
