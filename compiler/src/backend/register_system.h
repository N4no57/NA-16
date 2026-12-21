#ifndef NA_16_REGISTER_SYSTEM_H
#define NA_16_REGISTER_SYSTEM_H

#include "../ir/ir.h"

typedef struct RegAllocSpace {
    IRBlockID rpo;
    size_t instruction;
} RegAllocSpace;

typedef struct AllocTemp {
    IRValueID temp;
    const CType *type;    // book keeping
} AllocTemp;

typedef struct RegAlloc {
    RegAllocSpace start;
    RegAllocSpace end;
    AllocTemp temp;
    int r;
    bool fixed;
    bool spilled;
} RegAlloc;

typedef struct StackAlloc {
    IRValueID id;
    i64 offset; // start pos relative to bp
} StackAlloc;

typedef struct GenCTX GenCTX;

int get_allocation(const Vector *allocations, RegAlloc **retval, IRValueID id);
int get_s_allocation(const Vector *allocations, StackAlloc **retval, IRValueID id);

const char *scratch_name(int r);
void allocate_register(GenCTX *ctx);

#endif //NA_16_REGISTER_SYSTEM_H
