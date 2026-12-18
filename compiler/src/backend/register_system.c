#include <stdlib.h>
#include <string.h>

#include "register_system.h"
#include "na16_codegen.h"

static bool registers[REG_COUNT] = {0};
static const char *register_names[REG_COUNT] = {
    "r0",
    "r1",
    "r2",
    "r3",
    "r7",
    "r4",
    "r5",
    "r6",
};

static int scratch_alloc() {
    for (int i = 0; i < REG_COUNT; i++) {
        if (registers[i] == false) {
            registers[i] = true;
            return i;
        }
    }
    return -1;
}

static void scratch_free(const int r) {
    if (r < 0) return;
    if (r > 7) return;

    registers[r] = false;
}

const char *scratch_name(const int r) {
    if (r < 0) return nullptr;
    if (r > 7) return nullptr;

    return register_names[r];
}

int get_allocation(const Vector *allocations, RegAlloc **retval, const IRValueID id) {
    for (size_t i = 0; i < allocations->length; i++) {
        RegAlloc alloc;
        vector_get(allocations, i, &alloc);
        if (alloc.temp == id) {
            *retval = (RegAlloc *)allocations->data + i;
            return 0;
        }
    }

    *retval = nullptr;
    return -1;
}

int get_s_allocation(const Vector *allocations, StackAlloc **retval, const IRValueID id) {
    for (size_t i = 0; i < allocations->length; i++) {
        StackAlloc alloc;
        vector_get(allocations, i, &alloc);
        if (alloc.id == id) {
            *retval = (StackAlloc *)allocations->data + i;
            return 0;
        }
    }

    *retval = nullptr;
    return -1;
}

static bool have_visited(Vector *visited, IRBlockID block) {
    for (IRBlockID i = 0; i < visited->length; i++) {
        const IRBlockID *data = visited->data;
        const IRBlockID node = data[i];

        if (node == block) return true;
    }

    return false;
}

static void block_dfs(GenCTX *ctx, const IRBasicBlock *block, Vector *visited) {
    const IRInstruction *instruction = (IRInstruction *)block->instructions.data + (block->instructions.length - 1);
    IRBlockID id = (IRBlockID)(((u64)block - (u64)ctx->function->blocks.data) / sizeof(IRBasicBlock));
    if (!have_visited(visited, id)) vector_push(visited, &id);

    switch (instruction->kind) {
        case IR_INSTRUCTION_JUMP: {
            id = instruction->data.jump_instruction.target;

            if (!have_visited(visited, id)) {
                block_dfs(ctx, (IRBasicBlock *)ctx->function->blocks.data + id, visited);
            }
        } break;
        case IR_INSTRUCTION_BRANCH: {
            id = instruction->data.branch_instruction.true_target;

            if (!have_visited(visited, id)) {
                block_dfs(ctx, (IRBasicBlock *)ctx->function->blocks.data + id, visited);
            }

            id = instruction->data.branch_instruction.false_target;

            if (!have_visited(visited, id)) {
                block_dfs(ctx, (IRBasicBlock *)ctx->function->blocks.data + id, visited);
            }
        } break;
        case IR_INSTRUCTION_RETURN: break; // no successor so NEXT
        default: {
            id++;
            if (id >= ctx->function->blocks.length) break;

            if (!have_visited(visited, id)) {
                block_dfs(ctx, (IRBasicBlock *)ctx->function->blocks.data + id, visited);
            }
        } break;
    }
}

static IRBlockID *rpo(GenCTX *ctx) {
    Vector visited = {0};
    vector_init(&visited, sizeof(IRBlockID));

    const IRBasicBlock *block = ctx->function->blocks.data;
    block_dfs(ctx, block, &visited);

    IRBlockID *result = malloc(ctx->function->blocks.length * sizeof(IRBlockID));
    for (IRBlockID i = (IRBlockID)ctx->function->blocks.length; i-- > 0;) {
        const IRBlockID *visit = visited.data;
        result[i] = visit[ctx->function->blocks.length - 1 - i];
    }

    vector_destroy(&visited);
    return result;
}

static bool position_before(
    IRBlockID ar, size_t ai,
    IRBlockID br, size_t bi
) {
    return ar < br || (ar == br && ai < bi);
}

static bool position_before_equal(
    IRBlockID ar, size_t ai,
    IRBlockID br, size_t bi
) {
    return ar < br || (ar == br && ai < bi) || (ar == br && ai == bi);
}

static void sort_reg_allocs(const Vector *allocs) {
    if (allocs->length == 0) return;

    RegAlloc *data = allocs->data;
    bool swapped = false;

    for (size_t i = 0; i < allocs->length - 1; i++) {
        swapped = false;
        for (size_t j = 0; j < allocs->length - i - 1; j++) {
            if (position_before(data[j].start.rpo, data[j].start.instruction, data[j + 1].start.rpo, data[j + 1].start.instruction)) continue;

            const RegAlloc tmp = data[j];
            data[j] = data[j + 1];
            data[j + 1] = tmp;
            swapped = true;
        }

        if (!swapped) break;
    }
}

static void check_alloc(GenCTX *ctx, const IRBlockID block, const size_t inst_idx, const IRValueID value) {
    RegAlloc *alloc;
    const int res = get_allocation(&ctx->registers, &alloc, value);

    if (res == 0) {
        if (position_before(block, inst_idx,
                    alloc->start.rpo, alloc->start.instruction)) {
            alloc->start.rpo = block;
            alloc->start.instruction = inst_idx;
        }

        if (position_before(alloc->end.rpo, alloc->end.instruction,
                            block, inst_idx)) {
            alloc->end.rpo = block;
            alloc->end.instruction = inst_idx;
        }

        return;
    }

    const RegAlloc new_alloc = {
        .start = {
            .rpo = block,
            .instruction = inst_idx
        },
        .end = {
            .rpo = block,
            .instruction = inst_idx
        },
        .temp = value,
        .r = -1
    };

    vector_push(&ctx->registers, &new_alloc);
}

void allocate_register(GenCTX *ctx) {
    IRBlockID *rpo_blocks = rpo(ctx);
    // make new list that uses the block as the idk and the rpo blocks as the value
    IRBlockID *rpo_idx = malloc(ctx->function->blocks.length * sizeof(IRBlockID));
    for (IRBlockID i = 0; i < ctx->function->blocks.length; i++) {
        const IRBlockID idx = rpo_blocks[i];
        rpo_idx[idx] = i;
    }

    free(rpo_blocks); rpo_blocks = nullptr;
    vector_init(&ctx->registers, sizeof(RegAlloc));

    // function param beyatch
    for (size_t i = 0; i < ctx->function->parameters.length; i++) {
        const IRDeclaration *param = (IRDeclaration *)ctx->function->parameters.data + i;

        const RegAlloc new_alloc = {
            .start = {
                .rpo = rpo_idx[0],
                .instruction = 0
            },
            .end = {
                .rpo = rpo_idx[0],
                .instruction = 0
            },
            .temp = param->value.data.temporary,
            .r = (int)i
        };

        vector_push(&ctx->registers, &new_alloc);
    }

    for (IRBlockID i = 0; i < ctx->function->blocks.length; i++) {
        const IRBasicBlock *block = (IRBasicBlock *)ctx->function->blocks.data + i;
        for (size_t j = 0; j < block->instructions.length; j++) {
            const IRInstruction *instruction = (IRInstruction *)block->instructions.data + j;
            if (instruction->kind == IR_INSTRUCTION_ALLOCATE) continue;

            switch (instruction->kind) {
                case IR_INSTRUCTION_CONSTANT:
                    break;
                case IR_INSTRUCTION_LOAD: {
                    if (instruction->data.load_instruction.result.kind != IR_VALUE_TEMPORARY) break;
                    check_alloc(ctx, rpo_idx[i], j, instruction->data.load_instruction.result.data.temporary);
                } break;
                case IR_INSTRUCTION_STORE: {
                    if (instruction->data.store_instruction.value.kind != IR_VALUE_TEMPORARY) break;
                    check_alloc(ctx, rpo_idx[i], j, instruction->data.store_instruction.value.data.temporary);
                } break;
                case IR_INSTRUCTION_ADDRESS:
                case IR_INSTRUCTION_NEGATE:
                case IR_INSTRUCTION_BITWISE_NOT:
                case IR_INSTRUCTION_LOGICAL_NOT:
                    break;
                case IR_INSTRUCTION_ADD:
                case IR_INSTRUCTION_SUBTRACT:
                case IR_INSTRUCTION_MULTIPLY:
                case IR_INSTRUCTION_DIVIDE:
                case IR_INSTRUCTION_MODULO:
                case IR_INSTRUCTION_BITWISE_AND:
                case IR_INSTRUCTION_BITWISE_OR:
                case IR_INSTRUCTION_BITWISE_XOR:
                case IR_INSTRUCTION_SHIFT_LEFT:
                case IR_INSTRUCTION_SHIFT_RIGHT: {
                    if (instruction->data.binary_instruction.lhs.kind == IR_VALUE_TEMPORARY)
                        check_alloc(ctx, rpo_idx[i], j, instruction->data.binary_instruction.lhs.data.temporary);
                    if (instruction->data.binary_instruction.rhs.kind == IR_VALUE_TEMPORARY)
                        check_alloc(ctx, rpo_idx[i], j, instruction->data.binary_instruction.rhs.data.temporary);
                    if (instruction->data.binary_instruction.result.kind == IR_VALUE_TEMPORARY)
                        check_alloc(ctx, rpo_idx[i], j, instruction->data.binary_instruction.result.data.temporary);
                } break;
                case IR_INSTRUCTION_EQUAL:
                case IR_INSTRUCTION_NOT_EQUAL:
                case IR_INSTRUCTION_LESS_THAN:
                case IR_INSTRUCTION_LESS_EQUAL:
                case IR_INSTRUCTION_GREATER_THAN:
                case IR_INSTRUCTION_GREATER_EQUAL: {
                    if (instruction->data.binary_instruction.lhs.kind == IR_VALUE_TEMPORARY)
                        check_alloc(ctx, rpo_idx[i], j, instruction->data.binary_instruction.lhs.data.temporary);
                    if (instruction->data.binary_instruction.rhs.kind == IR_VALUE_TEMPORARY)
                        check_alloc(ctx, rpo_idx[i], j, instruction->data.binary_instruction.rhs.data.temporary);
                } break;
                case IR_INSTRUCTION_CAST:
                case IR_INSTRUCTION_JUMP:
                case IR_INSTRUCTION_BRANCH:
                case IR_INSTRUCTION_CALL:
                    break;
                case IR_INSTRUCTION_RETURN: {
                    if (!instruction->data.return_instruction.has_value) break;
                    if (instruction->data.return_instruction.value.kind != IR_VALUE_TEMPORARY) break;

                    check_alloc(ctx, rpo_idx[i], j, instruction->data.return_instruction.value.data.temporary);
                } break;
                default:
                    break;
            }
        }
    }

    free(rpo_idx); rpo_idx = nullptr;
    sort_reg_allocs(&ctx->registers);

    Vector active = {0};
    vector_init(&active, sizeof(RegAlloc *));
    vector_reserve(&active, REG_COUNT);

    for (IRBlockID i = 0; i < ctx->registers.length; i++) {
        const RegAlloc **active_list = active.data;
        RegAlloc *data = ctx->registers.data;
        RegAlloc *cur = &data[i];

        // the old and weak must PERISH
        for (size_t j = 0; j < active.length;) {
            if (position_before_equal(active_list[j]->end.rpo, active_list[j]->end.instruction, cur->start.rpo, cur->start.instruction)) {
                scratch_free(active_list[j]->r);
                vector_swap_remove(&active, j, nullptr);
            } else {
                j++;
            }
        }

        const int r = scratch_alloc();

        if (r != -1) {
            cur->r = r;
            vector_push(&active, &cur);
        } else {
            // spill or sum idk
        }
    }

    memset(registers, false, REG_COUNT * sizeof(bool));
    vector_destroy(&active);
}
