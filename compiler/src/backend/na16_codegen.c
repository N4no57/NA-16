#include <stdlib.h>
#include <string.h>

#include "na16_codegen.h"

// TODO this shi sum weird ass hybrid of IR and this target or what not

// ABI
// RO retval
// R0-R3 args
// R4-R6 callee saved
// R7 scratch

#define REG_COUNT 8
#define SCRATCH_REG (REG_COUNT - 4)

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

typedef struct GenCTX {
    Vector registers;   // RegAlloc
    Vector stack;       // StackAlloc
    FILE *output;
    IRFunction *function;
    IRBasicBlock *block;

    struct {
        bool reg_used[SCRATCH_REG];
    };

    const TargetInfo *target;
} GenCTX;

static const char *alInstructions[] = {
    [IR_INSTRUCTION_ADD] = "add",
    [IR_INSTRUCTION_SUBTRACT] = "sub",
    [IR_INSTRUCTION_BITWISE_AND] = "and",
    [IR_INSTRUCTION_BITWISE_OR] = "or",
    [IR_INSTRUCTION_BITWISE_XOR] = "xor",
    [IR_INSTRUCTION_SHIFT_LEFT] = "lsh",
    [IR_INSTRUCTION_SHIFT_RIGHT] = "rsh",
};

static const char *branchInstructionSigned[] = {
    [IR_INSTRUCTION_EQUAL] = "je",
    [IR_INSTRUCTION_NOT_EQUAL] = "jne",
    [IR_INSTRUCTION_GREATER_THAN] = "jg",
    [IR_INSTRUCTION_GREATER_EQUAL] = "jge",
    [IR_INSTRUCTION_LESS_THAN] = "jl",
    [IR_INSTRUCTION_LESS_EQUAL] = "jle",
};

static const char *branchInstructionUnsigned[] = {
    [IR_INSTRUCTION_EQUAL] = "je",
    [IR_INSTRUCTION_NOT_EQUAL] = "jne",
    [IR_INSTRUCTION_GREATER_THAN] = "ja",
    [IR_INSTRUCTION_GREATER_EQUAL] = "jae",
    [IR_INSTRUCTION_LESS_THAN] = "jb",
    [IR_INSTRUCTION_LESS_EQUAL] = "jbe",
};

static bool registers[SCRATCH_REG] = {0};
static const char *register_names[SCRATCH_REG] = {
    "r7",
    "r4",
    "r5",
    "r6",
};

static int scratch_alloc() {
    for (int i = 0; i < SCRATCH_REG; i++) {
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

static const char *scratch_name(const int r) {
    if (r < 0) return nullptr;
    if (r > 7) return nullptr;

    return register_names[r];
}

static int get_allocation(const Vector *allocations, RegAlloc **retval, const IRValueID id) {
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

static int get_s_allocation(const Vector *allocations, StackAlloc **retval, const IRValueID id) {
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

            RegAlloc tmp = data[j];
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

static void allocate_register(GenCTX *ctx) {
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
    vector_reserve(&active, SCRATCH_REG);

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

    memset(registers, false, SCRATCH_REG * sizeof(bool));
    vector_destroy(&active);
}

static void leave_function(GenCTX *ctx) {
    if (ctx->reg_used[3]) fprintf(ctx->output, "\n\t\tpop r6");
    if (ctx->reg_used[2]) fprintf(ctx->output, "\n\t\tpop r5");
    if (ctx->reg_used[1]) fprintf(ctx->output, "\n\t\tpop r4");
    fprintf(ctx->output, "\n\t\tmov sp, bp");
    fprintf(ctx->output, "\n\t\tpop bp");
}

static bool emit_value(GenCTX *ctx, const IRValue *value) {
    switch (value->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            fprintf(ctx->output, "%llu", value->data.integer_constant);
        } return true;
        case IR_VALUE_TEMPORARY: {
            RegAlloc *alloc;
            int res = get_allocation(&ctx->registers, &alloc, value->data.temporary);
            if (res != -1) {
                fprintf(ctx->output, "%s", scratch_name(alloc->r));
                return true;
            }

            StackAlloc *stack_alloc;
            res = get_s_allocation(&ctx->stack, &stack_alloc, value->data.temporary);

            if (res != -1) {
                fprintf(ctx->output, "bp - %zu", stack_alloc->offset);
                return true;
            }
        } return false;
        default:
            break;
    }

    return false;
}

static bool emit_return(GenCTX *ctx, const IRInstruction *inst) {
    if (!inst->data.return_instruction.has_value) {
        leave_function(ctx);
        fprintf(ctx->output, "\n\t\tret");
        return true;
    }

    const IRValue *value = &inst->data.return_instruction.value;

    RegAlloc *alloc;
    get_allocation(&ctx->registers, &alloc, value->data.temporary);

    if (
        (alloc &&
        inst->data.return_instruction.value.kind == IR_VALUE_TEMPORARY &&
        alloc->r != 0) ||
        inst->data.return_instruction.value.kind != IR_VALUE_TEMPORARY
    ) {
        fprintf(ctx->output, "\n\t\tmov r0, ");
        emit_value(ctx, value);
    }

    leave_function(ctx);
    fprintf(ctx->output, "\n\t\tret");
    return true;
}

static bool emit_instruction(GenCTX *ctx, const IRInstruction *inst) {
    switch (inst->kind) {
        case IR_INSTRUCTION_CONSTANT:
        case IR_INSTRUCTION_ALLOCATE:
            break;
        case IR_INSTRUCTION_LOAD: {
            fprintf(ctx->output, "\n\t\tmov ");
            emit_value(ctx, &inst->data.load_instruction.result);
            fprintf(ctx->output, ", [");
            emit_value(ctx, &inst->data.load_instruction.address);
            fprintf(ctx->output, "]");
        } return true;
        case IR_INSTRUCTION_STORE: {
            fprintf(ctx->output, "\n\t\tmov ");
            fprintf(ctx->output, "[");
            emit_value(ctx, &inst->data.store_instruction.address);
            fprintf(ctx->output, "], ");
            emit_value(ctx, &inst->data.store_instruction.value);
        } return true;
        case IR_INSTRUCTION_ADDRESS:
            break;
        case IR_INSTRUCTION_NEGATE: {
            fprintf(ctx->output, "\n\t\tsub ");
            emit_value(ctx, &inst->data.binary_instruction.result);
            fprintf(ctx->output, ", 0, ");
            emit_value(ctx, &inst->data.binary_instruction.lhs);
        } return true;
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
        case IR_INSTRUCTION_MULTIPLY:
        case IR_INSTRUCTION_DIVIDE:
        case IR_INSTRUCTION_MODULO:
            break;
        case IR_INSTRUCTION_ADD: 
        case IR_INSTRUCTION_SUBTRACT:
        case IR_INSTRUCTION_BITWISE_AND:
        case IR_INSTRUCTION_BITWISE_OR:
        case IR_INSTRUCTION_BITWISE_XOR:
        case IR_INSTRUCTION_SHIFT_LEFT:
        case IR_INSTRUCTION_SHIFT_RIGHT: {
            fprintf(ctx->output, "\n\t\t%s ", alInstructions[inst->kind]);
            emit_value(ctx, &inst->data.binary_instruction.result);
            fprintf(ctx->output, ", ");
            emit_value(ctx, &inst->data.binary_instruction.lhs);
            fprintf(ctx->output, ", ");
            emit_value(ctx, &inst->data.binary_instruction.rhs);
        } return true;
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL:{
            fprintf(ctx->output, "\n\t\tcmp ");
            emit_value(ctx, &inst->data.binary_instruction.lhs);
            fprintf(ctx->output, ", ");
            emit_value(ctx, &inst->data.binary_instruction.rhs);
        } break;
        case IR_INSTRUCTION_CAST:
            break;
        case IR_INSTRUCTION_JUMP: {
            fprintf(ctx->output, "\n\t\tjmp ");
            fprintf(ctx->output, ".%s_L%d", ctx->function->name, inst->data.jump_instruction.target);
        } break;
        case IR_INSTRUCTION_BRANCH: {
            // assume always preceded by cmp inst
            const size_t inst_idx = ((u64)inst - (u64)ctx->block->instructions.data) / sizeof(IRInstruction);
            IRInstruction *cmp = (IRInstruction *)ctx->block->instructions.data + inst_idx - 1;
            fprintf(ctx->output, "\n\t\t%s ", branchInstructionSigned[cmp->kind]);
            fprintf(ctx->output, ".%s_L%d", ctx->function->name, inst->data.branch_instruction.true_target);

            if (inst->data.branch_instruction.false_target == ctx->block->id + 1) break;
            fprintf(ctx->output, "\n\t\tjmp ");
            fprintf(ctx->output, ".%s_L%d", ctx->function->name, inst->data.branch_instruction.false_target);
        } break;
        case IR_INSTRUCTION_CALL:
            break;
        case IR_INSTRUCTION_RETURN:
            return emit_return(ctx, inst);
        default: break;
    }

    return true;
}

static bool emit_basic_block(GenCTX *ctx) {
    for (size_t i = 0; i < ctx->block->instructions.length; i++) {
        if (!emit_instruction(ctx, &((IRInstruction *)ctx->block->instructions.data)[i])) return false;
    }

    return true;
}

static bool emit_function(GenCTX *ctx, IRFunction *function) {
    if (ctx == nullptr || function == nullptr) return false;
    // first up is to collect every temporary and add that to a list
    // then track its lifetime
    // finally greedily assign registers because I can
    ctx->function = function;
    allocate_register(ctx);

    for (size_t i = 0; i < ctx->registers.length; i++) {
        const RegAlloc *alloc = (RegAlloc *)ctx->registers.data + i;
        if (alloc->r < 0) continue;
        ctx->reg_used[alloc->r] = true;
    }

    // calculate stack sub amount
    vector_init(&ctx->stack, sizeof(StackAlloc));
    size_t stack_size = 0;
    {
        const IRBasicBlock *block = function->blocks.data;
        const IRInstruction *inst = block->instructions.data;
        while (inst->kind == IR_INSTRUCTION_ALLOCATE) {
            stack_size += ctype_size(inst->data.allocate_instruction.type, ctx->target);
            StackAlloc alloc = {
                .id = inst->data.allocate_instruction.address.data.temporary,
                .offset = stack_size
            };

            vector_push(&ctx->stack, &alloc);
            inst++;
        }
    }

    fprintf(ctx->output, "\n%s:", function->name);
    {
        IRBasicBlock *block = function->blocks.data;
        fprintf(ctx->output, "\n\t.%s_L%d:", function->name, block->id);
        fprintf(ctx->output, "\n\t\tpush bp");
        fprintf(ctx->output, "\n\t\tmov bp, sp");
        if (stack_size > 0) {
            fprintf(ctx->output, "\n\t\tmov r7, sp");
            fprintf(ctx->output, "\n\t\tsub r7, r7, %zu", stack_size);
            fprintf(ctx->output, "\n\t\tmov sp, r7");
        }

        if (ctx->reg_used[1]) fprintf(ctx->output, "\n\t\tpush r4");
        if (ctx->reg_used[2]) fprintf(ctx->output, "\n\t\tpush r5");
        if (ctx->reg_used[3]) fprintf(ctx->output, "\n\t\tpush r6");

        ctx->block = block;
        if (!emit_basic_block(ctx)) return false;
    }

    for (size_t i = 1; i < function->blocks.length; i++) {
        IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        fprintf(ctx->output, "\n\t.%s_L%d:", function->name, block->id);
        ctx->block = block;
        if (!emit_basic_block(ctx)) return false;
    }

    memset(ctx->reg_used, false, SCRATCH_REG * sizeof(bool));
    return true;
}

bool na16_emit_module(FILE *output, const IRModule *module, const TargetInfo *target) {
    if (output == nullptr || module == nullptr || target == nullptr) return false;
    GenCTX ctx = {
        .registers = {0},
        .output = output,
        .function = nullptr,
        .block = nullptr,
        .reg_used = {0},
        .target = target
    };

    // TODO handle globals and static an all that shi

    fprintf(output, ".section text");

    // place all globals
    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        fprintf(output, "\n.global %s", ((IRFunction *)module->IRFunctions.data)[i].name);
    }

    putc('\n', output);
    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        if (!emit_function(&ctx, &((IRFunction *)module->IRFunctions.data)[i])) return false;
        putc('\n', output);
    }

    return !ferror(output);
}
