#ifndef NA_16_NA16_CODEGEN_H
#define NA_16_NA16_CODEGEN_H

#include <stdio.h>

#include "../ir/ir.h"
#include "../target/target.h"

// ABI
// RO retval
// R0-R3 args
// R4-R6 callee saved
// R7 scratch
#define REG_COUNT 8

typedef struct GenCTX {
    Vector registers;   // RegAlloc
    Vector stack;       // StackAlloc
    FILE *output;
    IRModule *module;   // for debug purposes
    IRFunction *function;
    IRBasicBlock *block;

    struct {
        bool reg_used[REG_COUNT];
    };

    const TargetInfo *target;
} GenCTX;

bool na16_emit_module(const char *fn, IRModule *module, const TargetInfo *target);

#endif //NA_16_NA16_CODEGEN_H
