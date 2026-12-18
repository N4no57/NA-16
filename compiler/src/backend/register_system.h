#ifndef NA_16_REGISTER_SYSTEM_H
#define NA_16_REGISTER_SYSTEM_H

#include "../ir/ir.h"

typedef struct RegAlloc {
    struct {
        IRBlockID rpo;
        size_t instruction;
    } start;

    struct {
        IRBlockID rpo;
        size_t instruction;
    } end;

    IRValueID temp;
    int r;
} RegAlloc;

typedef struct StackAlloc {
    IRValueID id;
    size_t offset; // start pos relative to bp
} StackAlloc;

typedef struct GenCTX GenCTX;

int get_allocation(const Vector *allocations, RegAlloc **retval, IRValueID id);
int get_s_allocation(const Vector *allocations, StackAlloc **retval, IRValueID id);

const char *scratch_name(int r);
void allocate_register(GenCTX *ctx);

#endif //NA_16_REGISTER_SYSTEM_H
