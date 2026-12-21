#include <stdlib.h>
#include <string.h>

#include "register_system.h"
#include "na16_codegen.h"

typedef struct FixedSpace {
    RegAllocSpace start;
    RegAllocSpace end;

    IRValueID vreg;
} FixedSpace;

typedef struct Register {
    Vector fixed_allocations; // RegAllocSpace
    bool currently_allocated;
} Register;

static Register registers[REG_COUNT] = {0};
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

static bool position_before(const RegAllocSpace a, const RegAllocSpace b) {
    return a.rpo < b.rpo || (a.rpo == b.rpo && a.instruction < b.instruction);
}

static bool position_before_equal(const RegAllocSpace a, const RegAllocSpace b) {
    return position_before(a, b) || (a.rpo == b.rpo && a.instruction == b.instruction);
}

static bool spaces_interfere(
    const RegAllocSpace as,
    const RegAllocSpace ae,
    const RegAllocSpace bs,
    const RegAllocSpace be
) {
    return  !(position_before_equal(ae, bs) ||
            position_before_equal(be, as));
}

static FixedSpace *get_fs_alloc(const IRValueID vreg, const int reg) {
    FixedSpace *fs = registers[reg].fixed_allocations.data;

    for (size_t i = 0; i < registers[reg].fixed_allocations.length; i++) {
        if (fs[i].vreg != vreg) continue;

        return &fs[i];
    }

    return nullptr;
}

static void check_fixed_alloc(const RegAllocSpace *start, const IRValueID vreg, const int reg) {
    FixedSpace *alloc = get_fs_alloc(vreg, reg);

    if (alloc) {
        if (position_before(*start, alloc->start)) {
            alloc->start = *start;
        }

        if (position_before(alloc->end, *start)) {
            alloc->end = *start;
        }

        return;
    }

    const FixedSpace new_alloc = {
        .start = *start,
        .end = *start,
        .vreg = vreg
    };

    vector_push(&registers[reg].fixed_allocations, &new_alloc);
}

static bool interferes_with_fixed_alloc(const RegAlloc *alloc, const int reg) {
    const FixedSpace *fs = registers[reg].fixed_allocations.data;

    for (size_t i = 0; i < registers[reg].fixed_allocations.length; i++) {
        if (!spaces_interfere(alloc->start, alloc->end, fs[i].start, fs[i].end)) continue;

        return true;
    }

    return false;
}

static int scratch_alloc(const RegAlloc *alloc) {
    for (int i = 0; i < REG_COUNT; i++) {
        if (interferes_with_fixed_alloc(alloc, i))
            continue;

        if (registers[i].currently_allocated == true)
            continue;

        registers[i].currently_allocated = true;
        return i;
    }
    return -1;
}

static bool interferes_with_other_fs(const RegAlloc *alloc, const int reg) {
    if (reg < 0 || reg >= REG_COUNT) return false;
    if (alloc->r != reg) return false;

    const FixedSpace *fs = registers[reg].fixed_allocations.data;

    for (size_t i = 0; i < registers[reg].fixed_allocations.length; i++) {
        if (fs[i].vreg == alloc->temp.temp) continue;
        if (!spaces_interfere(alloc->start, alloc->end, fs[i].start, fs[i].end)) continue;

        return true;
    }

    return false;
}

static int reg_alloc(const RegAlloc *alloc) {
    if (alloc->fixed) {
        if (interferes_with_other_fs(alloc, alloc->r))
            return -1;

        return alloc->r;
    }

    return scratch_alloc(alloc);
}

static void scratch_free(const int r) {
    if (r < 0) return;
    if (r >= REG_COUNT) return;

    registers[r].currently_allocated = false;
}

const char *scratch_name(const int r) {
    if (r < 0) return nullptr;
    if (r >= REG_COUNT) return nullptr;

    return register_names[r];
}

int get_allocation(const Vector *allocations, RegAlloc **retval, const IRValueID id) {
    for (size_t i = 0; i < allocations->length; i++) {
        RegAlloc alloc;
        vector_get(allocations, i, &alloc);
        if (alloc.temp.temp == id) {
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

static bool have_visited(const Vector *visited, const IRBlockID block) {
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
    // rpo blocks array will always be how many blocks there are
    // from the IR so it should NEVER be any smaller

    Vector visited = {0};
    vector_init(&visited, sizeof(IRBlockID));
    vector_reserve(&visited, ctx->function->blocks.length);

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

static void sort_reg_allocs(const Vector *allocs) {
    if (allocs->length == 0) return;

    RegAlloc *data = allocs->data;
    bool swapped = false;

    for (size_t i = 0; i < allocs->length - 1; i++) {
        swapped = false;
        for (size_t j = 0; j < allocs->length - i - 1; j++) {
            if (position_before(data[j].start, data[j + 1].start)) continue;

            const RegAlloc tmp = data[j];
            data[j] = data[j + 1];
            data[j + 1] = tmp;
            swapped = true;
        }

        if (!swapped) break;
    }
}

static void check_alloc(GenCTX *ctx, const RegAllocSpace space, const IRValue *value) {
    // needs to check and update fixed allocations first... It's because that's why
    for (int i = 0; i < REG_COUNT; i++) {
        FixedSpace *fs = get_fs_alloc(value->data.temporary, i);

        if (!fs) continue;

        if (position_before(space, fs->start)) {
            fs->start = space;
        }

        if (position_before(fs->end, space)) {
            fs->end = space;
        }
    }

    RegAlloc *alloc;
    const int res = get_allocation(&ctx->registers, &alloc, value->data.temporary);

    if (res == 0) {
        if (position_before(space, alloc->start)) {
            alloc->start = space;
        }

        if (position_before(alloc->end, space)) {
            alloc->end = space;
        }

        return;
    }

    const RegAlloc new_alloc = {
        .start = space,
        .end = space,
        .temp = {
            .temp = value->data.temporary,
            .type = value->type
        },
        .r = -1
    };

    vector_push(&ctx->registers, &new_alloc);
}

static void check_func_boundary(const GenCTX *ctx, const RegAllocSpace call) {
    const RegAllocSpace space_start = {
        .rpo = call.rpo,
        .instruction = 0
    };

    const RegAllocSpace space_end = {
        .rpo = call.rpo + 1,
        .instruction = 0
    };

    for (size_t i = 0; i < ctx->registers.length; i++) {
        RegAlloc *alloc = (RegAlloc *)ctx->registers.data + i;
        if ( // TODO verify, check that only allocations in this block get through
            !(position_before(alloc->start, space_end) &&
            position_before(space_start, alloc->end))
        ) continue;
        // check if it does cross boundary
        if (!position_before(alloc->start, call)) continue;
        if (!position_before(call, alloc->end)) continue;

        // crosses call boundary
        // so attempt to pre-allocate into callee saved registers
        const int old_r = alloc->r;
        for (size_t reg = 5; reg < REG_COUNT; reg++) {
            alloc->r = (int)reg;
            if (interferes_with_other_fs(alloc, (int)reg)) continue;

            FixedSpace *fs = get_fs_alloc(alloc->temp.temp, old_r);
            if (fs) {
                FixedSpace save;

                const size_t id = ((u64)fs - (u64)registers[old_r].fixed_allocations.data) / sizeof(FixedSpace);
                vector_swap_remove(&registers[old_r].fixed_allocations, id, &save);
                vector_push(&registers[alloc->r].fixed_allocations, &save);
                break;
            }

            alloc->fixed = true;
            check_fixed_alloc(&alloc->start, alloc->temp.temp, alloc->r);    // this creates a new fixed allocation
            check_fixed_alloc(&alloc->end, alloc->temp.temp, alloc->r);      // and this updates its end point
            // not confusing at all

            break;
        }
    }
}

static void init_registers(void) {
    for (int i = 0; i < REG_COUNT; i++) {
        vector_init(&registers[i].fixed_allocations, sizeof(FixedSpace));
    }
}

static void free_registers(void) {
    for (int i = 0; i < REG_COUNT; i++) {
        vector_destroy(&registers[i].fixed_allocations);
    }
}

static IRBlockID *build_rpo_index(const GenCTX *ctx, const IRBlockID *rpo_blocks) {
    if (!rpo_blocks) return nullptr;

    IRBlockID *rpo_idx = malloc(
        ctx->function->blocks.length * sizeof(IRBlockID)
    );

    for (IRBlockID i = 0; i < ctx->function->blocks.length; i++) {
        rpo_idx[rpo_blocks[i]] = i;
    }

    return rpo_idx;
}

static void allocate_parameters(GenCTX *ctx, const IRBlockID *rpo_idx) {
    for (size_t i = 0; i < ctx->function->parameters.length; i++) {
        const IRDeclaration *param = (IRDeclaration *)ctx->function->parameters.data + i;
        const RegAllocSpace space = {
            .rpo = rpo_idx[0],
            .instruction = 0
        };

        // TODO stack args for arguments after i = 3
        if (i > 3) {
            continue;
        }

        const IRValue *value = &param->value;

        // these HAVE to be temporaries
        check_fixed_alloc(&space, value->data.temporary, (int)i);
        check_alloc(ctx, space, value);

        RegAlloc *alloc;
        get_allocation(&ctx->registers, &alloc, value->data.temporary);
        alloc->fixed = true;
        alloc->r = (int)i;
    }
}

static void check_value_alloc(GenCTX *ctx, const RegAllocSpace space, const IRValue *value) {
    if (value->kind != IR_VALUE_TEMPORARY) return;

    check_alloc(ctx, space, value);
}

static void process_instruction(GenCTX *ctx, const IRInstruction *instruction, const RegAllocSpace space, Vector *function_calls) {
    if (instruction->kind == IR_INSTRUCTION_ALLOCATE) return;
    switch (instruction->kind) {
        case IR_INSTRUCTION_CONSTANT: {
            check_value_alloc(ctx, space, &instruction->data.constant_instruction.result);
        } break;
        case IR_INSTRUCTION_LOAD: {
            check_value_alloc(ctx, space, &instruction->data.load_instruction.result);
        } break;
        case IR_INSTRUCTION_STORE: {
            check_value_alloc(ctx, space, &instruction->data.store_instruction.value);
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
            check_value_alloc(ctx, space, &instruction->data.binary_instruction.lhs);
            check_value_alloc(ctx, space, &instruction->data.binary_instruction.rhs);
            check_value_alloc(ctx, space, &instruction->data.binary_instruction.result);
        } break;
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL: {
            check_value_alloc(ctx, space, &instruction->data.binary_instruction.lhs);
            check_value_alloc(ctx, space, &instruction->data.binary_instruction.rhs);
        } break;
        case IR_INSTRUCTION_CAST:
        case IR_INSTRUCTION_JUMP:
        case IR_INSTRUCTION_BRANCH:
            break;
        case IR_INSTRUCTION_CALL: {
            if (
                instruction->data.call_instruction.has_result &&
                instruction->data.call_instruction.result.kind == IR_VALUE_TEMPORARY
            ) {
                check_fixed_alloc(&space, instruction->data.call_instruction.result.data.temporary, 0);
                check_alloc(ctx, space, &instruction->data.call_instruction.result);

                RegAlloc *alloc;
                get_allocation(&ctx->registers, &alloc, instruction->data.call_instruction.result.data.temporary);
                alloc->fixed = true;
                alloc->r = 0;
            }

            check_value_alloc(ctx, space, &instruction->data.call_instruction.callee);


            for (size_t arg_c = 0; arg_c < instruction->data.call_instruction.argument_count; arg_c++) {
                const IRValue *arg = &instruction->data.call_instruction.arguments[arg_c];
                if (arg_c > 3) {
                    // TODO stack args for arguments after i = 3
                    continue;
                }

                //! this is wrong in some regard
                // TODO fix this shit cus my dumbass didn't do ts right bro
                // the problem is constants don't work for SHIIT
                // so sum like "foo(1);" just breaks

                if (arg->kind != IR_VALUE_TEMPORARY) continue;

                check_fixed_alloc(&space, arg->data.temporary, (int)arg_c);
                check_alloc(ctx, space, arg);

                RegAlloc *alloc;
                get_allocation(&ctx->registers, &alloc, arg->data.temporary);
                alloc->fixed = true;
                alloc->r = (int)arg_c;
            }

            vector_push(function_calls, &space);
        } break;
        case IR_INSTRUCTION_RETURN: {
            if (!instruction->data.return_instruction.has_value) break;
            check_value_alloc(ctx, space, &instruction->data.return_instruction.value);
        } break;
        default:
            break;
    }
}

static void collect_allocations(GenCTX *ctx, const IRBlockID *rpo_idx, Vector *function_calls) {
    for (IRBlockID i = 0; i < ctx->function->blocks.length; i++) {
        const IRBasicBlock *block =
            (IRBasicBlock *)ctx->function->blocks.data + i;

        for (size_t j = 0; j < block->instructions.length; j++) {
            const IRInstruction *instruction =
                (IRInstruction *)block->instructions.data + j;

            const RegAllocSpace space = {
                .rpo = rpo_idx[i],
                .instruction = j
            };

            process_instruction(
                ctx,
                instruction,
                space,
                function_calls
            );
        }
    }
}

static void process_function_calls(const GenCTX *ctx, const Vector *function_calls) {
    const RegAllocSpace *calls = function_calls->data;

    for (size_t i = 0; i < function_calls->length; i++) {
        check_func_boundary(ctx, calls[i]);
    }
}

static bool assign_registers(const GenCTX *ctx) {
    sort_reg_allocs(&ctx->registers);

    Vector active = {0};
    vector_init(&active, sizeof(RegAlloc *));
    vector_reserve(&active, REG_COUNT);

    for (size_t i = 0; i < ctx->registers.length; i++) {
        RegAlloc **active_list = active.data;
        RegAlloc *data = ctx->registers.data;
        RegAlloc *cur = &data[i];

        // Expire old allocations.
        for (size_t j = 0; j < active.length;) {
            if (position_before_equal(active_list[j]->end, cur->start)) {
                scratch_free(active_list[j]->r);
                vector_swap_remove(&active, j, nullptr);
            } else {
                j++;
            }
        }

        const int r = reg_alloc(cur);

        if (r != -1) {
            cur->r = r;
            vector_push(&active, &cur);
        } else {
            //* if spilled then this variable need loads and stores around it
            //* how would one go about this
            //* sure a simple boolean can tell if it did or did not spill but then what?
            //? how?
            //! I know
            //* go through this whole process
            //* every spilled value has to have loads and stores inserted around it
            //* try again until no registers spill
            cur->spilled = true;
            vector_destroy(&active);
            return true;
        }
    }

    vector_destroy(&active);
    return false;
}

static void insert_load(IRBasicBlock *block, const IRValue *address, const IRValue *new_value, size_t *idx) {
    const IRInstruction load = {
        .kind = IR_INSTRUCTION_LOAD,
        // .source_span = ,
        .data.load_instruction = {
            .address = *address,
            .result = *new_value
        }
    };

    vector_insert(&block->instructions, (*idx)++, &load);
}

static void insert_store(IRBasicBlock *block, const IRValue *address, const IRValue *new_value, size_t *idx) {
    const IRInstruction store = {
        .kind = IR_INSTRUCTION_STORE,
        // .source_span = ,
        .data.store_instruction = {
            .address = *address,
            .value = *new_value
        }
    };

    vector_insert(&block->instructions, (*idx)++, &store);
}

static void check_result(IRBasicBlock *block, IRInstruction **inst, const IRValue *value, const IRValue *address, const IRValue *new_value, const IRValueID vreg, size_t *idx) {
    if (value->kind != IR_VALUE_TEMPORARY) return;
    if (value->data.temporary != vreg) return;
    insert_store(block, address, new_value, idx);
    (*inst)++;
}

static bool check_value(IRBasicBlock *block, IRInstruction **inst, IRValue *value, const IRValue *address, const IRValue *new_value, const IRValueID vreg, size_t *idx) {
    if (value->kind != IR_VALUE_TEMPORARY) return false;
    if (value->data.temporary != vreg) return false;
    insert_load(block, address, new_value, idx);
    (*inst)++;
    return true;
}

static void gen_load_store(const GenCTX *ctx, IRBasicBlock *block, IRInstruction *instruction, const IRValue *address, const IRValueID vreg, size_t *idx) {
    // because checking this for a second time is kind of wasteful handle the vreg madness here
    const IRValue new_value = {
        .kind = IR_VALUE_TEMPORARY,
        .type = address->type,
        .data.temporary = ctx->function->last_id++
    };

    switch (instruction->kind) {
        case IR_INSTRUCTION_CONSTANT: {
            const bool inserted = check_value(block, &instruction, &instruction->data.constant_instruction.result, address, &new_value, vreg, idx);
            if (inserted) instruction->data.constant_instruction.result = new_value;
            (*idx)++; //* move past instruction in question
        } break;
        case IR_INSTRUCTION_LOAD: {
            // if (instruction->data.load_instruction.result.data.temporary != IR_VALUE_TEMPORARY) break;
            // if (instruction->data.load_instruction.result.data.)
        } break;
        case IR_INSTRUCTION_STORE: {
            // check_value_alloc(ctx, space, &instruction->data.store_instruction.value);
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
            bool inserted = check_value(block, &instruction, &instruction->data.binary_instruction.lhs, address, &new_value, vreg, idx);
            if (inserted) instruction->data.binary_instruction.lhs = new_value;
            inserted = check_value(block, &instruction, &instruction->data.binary_instruction.rhs, address, &new_value, vreg, idx);
            if (inserted) instruction->data.binary_instruction.rhs = new_value;
            (*idx)++; //* move past instruction in question
            const IRValue *res_val = &instruction->data.binary_instruction.result;
            check_result(block, &instruction, res_val, address, res_val, vreg, idx);
        } return;
        case IR_INSTRUCTION_EQUAL:
        case IR_INSTRUCTION_NOT_EQUAL:
        case IR_INSTRUCTION_LESS_THAN:
        case IR_INSTRUCTION_LESS_EQUAL:
        case IR_INSTRUCTION_GREATER_THAN:
        case IR_INSTRUCTION_GREATER_EQUAL: {
            bool inserted = check_value(block, &instruction, &instruction->data.binary_instruction.lhs, address, &new_value, vreg, idx);
            if (inserted) instruction->data.binary_instruction.lhs = new_value;
            inserted = check_value(block, &instruction, &instruction->data.binary_instruction.rhs, address, &new_value, vreg, idx);
            if (inserted) instruction->data.binary_instruction.rhs = new_value;
            (*idx)++; //* move past instruction in question
        } return;
        case IR_INSTRUCTION_CAST:
        case IR_INSTRUCTION_JUMP:
        case IR_INSTRUCTION_BRANCH:
            break;
        case IR_INSTRUCTION_CALL: {
            bool inserted = check_value(block, &instruction, &instruction->data.call_instruction.callee, address, &new_value, vreg, idx);
            if (inserted) instruction->data.call_instruction.callee = new_value;

            for (size_t arg_c = 0; arg_c < instruction->data.call_instruction.argument_count; arg_c++) {
                IRValue *arg = &instruction->data.call_instruction.arguments[arg_c];

                if (arg->kind != IR_VALUE_TEMPORARY) continue;

                inserted = check_value(block, &instruction, arg, address, &new_value, vreg, idx);
                if (inserted) instruction->data.call_instruction.arguments[arg_c] = new_value;
            }

            (*idx)++; //* move past instruction in question

            if (
                instruction->data.call_instruction.has_result &&
                instruction->data.call_instruction.result.kind == IR_VALUE_TEMPORARY
            ) {
                const IRValue *old_val = &instruction->data.call_instruction.result;
                check_result(block, &instruction, old_val, address, old_val, vreg, idx);
            }
        } return;
        case IR_INSTRUCTION_RETURN: {
            if (!instruction->data.return_instruction.has_value) break;
            const bool inserted = check_value(block, &instruction, &instruction->data.return_instruction.value, address, &new_value, vreg, idx);
            if (inserted) instruction->data.return_instruction.value = new_value;
            (*idx)++; //* move past instruction in question
        } return;
        default:
            break;
    }

    (*idx)++;
}

static void insert_load_store(const GenCTX *ctx, const RegAlloc *cur, const IRValue *address, const IRBlockID *rpo_blocks) {
    if (!rpo_blocks) return;
    IRBasicBlock *blocks = ctx->function->blocks.data;

    // these rpo id's get turned back to block id's with rpo_blocks
    for (IRBlockID b = cur->start.rpo; b <= cur->end.rpo; b++) {
        IRBasicBlock *block = &blocks[rpo_blocks[b]];
        IRInstruction *instructions = block->instructions.data;

        size_t i = cur->start.instruction;
        while (i < block->instructions.length) {
            IRInstruction *instruction = instructions + i;

            gen_load_store(ctx, block, instruction, address, cur->temp.temp, &i);
        }
    }
}

static void handle_spills(const GenCTX *ctx, const IRBlockID *rpo_blocks) {
    // the idea is to go through all the spilled registers
    // find where they are used and insert loads and stores before and after usage

    // TODO create heuristic for determining what to spill

    for (size_t i = 0; i < ctx->registers.length; i++) {
        RegAlloc *data = ctx->registers.data;
        RegAlloc *cur = data + i;

        if (!cur->spilled) continue;
        IRBasicBlock *blocks = ctx->function->blocks.data;

        IRInstruction alloc = {
            .kind = IR_INSTRUCTION_ALLOCATE,
            // .source_span = ,
            .data.allocate_instruction = {
                .address = {
                    .kind = IR_VALUE_TEMPORARY,
                    .type = cur->temp.type,
                    .data.temporary = ctx->function->last_id++
                },
                .type = cur->temp.type
            }
        };

        vector_insert(&blocks->instructions, 0, &alloc);
        insert_load_store(ctx, cur, &alloc.data.allocate_instruction.address, rpo_blocks);
        cur->spilled = false;
    }
}

void allocate_register(GenCTX *ctx) {
    IRBlockID *rpo_blocks = rpo(ctx);
    IRBlockID *rpo_idx = build_rpo_index(ctx, rpo_blocks);

    vector_init(&ctx->registers, sizeof(RegAlloc));
    init_registers();

    bool spilled = false;
    do {
        vector_clear(&ctx->registers);
        for (size_t i = 0; i < REG_COUNT; i++) {
            vector_clear(&registers[i].fixed_allocations);
        }

        allocate_parameters(ctx, rpo_idx);

        Vector function_calls = {0};
        vector_init(&function_calls, sizeof(RegAllocSpace));

        collect_allocations(ctx, rpo_idx, &function_calls);
        process_function_calls(ctx, &function_calls); // ! ts wrong also gotta fix this ASS stuff (TODO fix it)

        vector_destroy(&function_calls);

        spilled = assign_registers(ctx);
        if (spilled) handle_spills(ctx, rpo_blocks);
    } while (spilled);

    free(rpo_idx);
    free(rpo_blocks);
    free_registers();
    memset(registers, 0, REG_COUNT * sizeof(Register));
}
