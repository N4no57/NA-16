#include <stdlib.h>
#include <string.h>

#include "na16_codegen.h"
#include "register_system.h"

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

static void leave_function(GenCTX *ctx) {
    if (ctx->reg_used[7]) fprintf(ctx->output, "\n\t\tpop r6");
    if (ctx->reg_used[6]) fprintf(ctx->output, "\n\t\tpop r5");
    if (ctx->reg_used[5]) fprintf(ctx->output, "\n\t\tpop r4");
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
            if (res != -1 && !alloc->spilled) {
                fprintf(ctx->output, "%s", scratch_name(alloc->r));
                return true;
            }

            if (res != -1 && alloc->spilled) {
                fprintf(ctx->output, "(spilled) %s", scratch_name(alloc->r));
                return true;
            }

            StackAlloc *stack_alloc;
            res = get_s_allocation(&ctx->stack, &stack_alloc, value->data.temporary);

            if (res != -1) {
                fprintf(ctx->output, "bp - %zu", stack_alloc->offset);
                return true;
            }
        } return false;
        case IR_VALUE_LABEL: {
            fprintf(ctx->output, "%s", value->data.label);
        } return true;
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
        case IR_INSTRUCTION_CONSTANT: {
            fprintf(ctx->output, "\n\t\tmov ");
            emit_value(ctx, &inst->data.constant_instruction.result);
            fprintf(ctx->output, ", ");
            emit_value(ctx, &inst->data.constant_instruction.value);
        } return true;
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
            const IRInstruction *cmp = (IRInstruction *)ctx->block->instructions.data + inst_idx - 1;
            const char *branch_type = branchInstructionSigned[cmp->kind]; // TODO handle unsigned
            fprintf(ctx->output, "\n\t\t%s ", branch_type);
            fprintf(ctx->output, ".%s_L%d", ctx->function->name, inst->data.branch_instruction.true_target);

            if (inst->data.branch_instruction.false_target == ctx->block->id + 1) break;
            fprintf(ctx->output, "\n\t\tjmp ");
            fprintf(ctx->output, ".%s_L%d", ctx->function->name, inst->data.branch_instruction.false_target);
        } break;
        case IR_INSTRUCTION_CALL: {
            fprintf(ctx->output, "\n\t\tcall ");
            emit_value(ctx, &inst->data.call_instruction.callee);

            if (inst->data.call_instruction.has_result) {
                RegAlloc *alloc;
                get_allocation(&ctx->registers, &alloc, inst->data.call_instruction.result.data.temporary);

                if (
                    alloc &&
                    inst->data.call_instruction.result.kind == IR_VALUE_TEMPORARY &&
                    alloc->r == 0
                ) break;

                fprintf(ctx->output, "\n\t\tmov ");
                emit_value(ctx, &inst->data.call_instruction.result);
                fprintf(ctx->output, ", r0");
            }
        } break;
        case IR_INSTRUCTION_RETURN:
            return emit_return(ctx, inst);
        default: break;
    }

    return false;
}

static bool emit_basic_block(GenCTX *ctx) {
    for (size_t i = 0; i < ctx->block->instructions.length; i++) {
        if (!emit_instruction(ctx, &((IRInstruction *)ctx->block->instructions.data)[i])) return false;
    }

    return true;
}

static void check_registers(GenCTX *ctx) {
    for (size_t i = 0; i < ctx->registers.length; i++) {
        const RegAlloc *alloc = (RegAlloc *)ctx->registers.data + i;
        if (alloc->r < 0) continue;
        ctx->reg_used[alloc->r] = true;
    }
}

static void t(GenCTX *ctx, size_t *stack_size) { // TODO better name cus ts ASS
    // calculate stack sub amount
    vector_init(&ctx->stack, sizeof(StackAlloc));
    *stack_size = 0;
    {
        const IRBasicBlock *block = ctx->function->blocks.data;
        const IRInstruction *inst = block->instructions.data;
        while (inst->kind == IR_INSTRUCTION_ALLOCATE) {
            *stack_size += ctype_size(inst->data.allocate_instruction.type, ctx->target);
            StackAlloc alloc = {
                .id = inst->data.allocate_instruction.address.data.temporary,
                .offset = (i64)*stack_size
            };

            vector_push(&ctx->stack, &alloc);
            inst++;
        }

        for (size_t i = 0; i < ctx->registers.length; i++) {
            RegAlloc const *data = ctx->registers.data;
            const RegAlloc *cur = data + i;
            if (!cur->spilled) continue;

            *stack_size += 2;
            StackAlloc alloc = {
                .id = cur->temp.temp,
                .offset = (i64)*stack_size
            };

            vector_push(&ctx->stack, &alloc);
        }
    }

    if (ctx->function->parameters.length > 4) {
        uint16_t *parameter_sizes = malloc((ctx->function->parameters.length - 4) * sizeof(uint16_t));
        memset(parameter_sizes, 0, (ctx->function->parameters.length - 4) * sizeof(uint16_t));
        for (size_t i = 5; i < ctx->function->parameters.length; i++) {
            const IRDeclaration *params = ctx->function->parameters.data;
            const IRDeclaration *param = params + i;
            parameter_sizes[i - 4] = ctype_size(param->value.type, ctx->target);
        }

        i64 offset = -4; // return address + old rbp

        for (size_t i = 4; i < ctx->function->parameters.length; i++) {
            // idea is to generate stack allocations and see what happens
            //* later on I'll fill in the gaps better during the register allocation phase
            //* or do some magic work on this by creating a new phase
            const IRDeclaration *params = ctx->function->parameters.data;
            const IRDeclaration *param = params + i;

            offset += -parameter_sizes[i - 4];
            StackAlloc alloc = {
                .id = param->value.data.temporary,
                .offset = offset
            };

            vector_push(&ctx->stack, &alloc);
        }

        free(parameter_sizes);
    }
}

static void emit_prologue(const GenCTX *ctx, const size_t stack_size) {
    const IRBasicBlock *block = ctx->function->blocks.data;
    fprintf(ctx->output, "\n\t.%s_L%d:", ctx->function->name, block->id);
    fprintf(ctx->output, "\n\t\tpush bp");
    fprintf(ctx->output, "\n\t\tmov bp, sp");
    if (stack_size > 0) {
        fprintf(ctx->output, "\n\t\tmov r7, sp");
        fprintf(ctx->output, "\n\t\tsub r7, r7, %zu", stack_size);
        fprintf(ctx->output, "\n\t\tmov sp, r7");
    }

    if (ctx->reg_used[5]) fprintf(ctx->output, "\n\t\tpush r4");
    if (ctx->reg_used[6]) fprintf(ctx->output, "\n\t\tpush r5");
    if (ctx->reg_used[7]) fprintf(ctx->output, "\n\t\tpush r6");
}

static bool emit_function(GenCTX *ctx, IRFunction *function) {
    if (ctx == nullptr || function == nullptr) return false;
    size_t stack_size = 0;
    ctx->function = function;
    allocate_register(ctx);
    check_registers(ctx);
    t(ctx, &stack_size);

    fprintf(ctx->output, "\n%s:", function->name);
    emit_prologue(ctx, stack_size);
    for (size_t i = 0; i < function->blocks.length; i++) {
        IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;

        fprintf(ctx->output, "\n\t.%s_L%d:", function->name, block->id);

        ctx->block = block;
        if (!emit_basic_block(ctx)) return false;
    }

    memset(ctx->reg_used, false, REG_COUNT * sizeof(bool));
    return true;
}

bool na16_emit_module(const char *fn, IRModule *module, const TargetInfo *target) {
    if (fn == nullptr || module == nullptr || target == nullptr) return false;
    GenCTX ctx = {
        .registers = {0},
        .module = module,
        .function = nullptr,
        .block = nullptr,
        .reg_used = {0},
        .target = target
    };


    FILE *output = fopen(fn, "w");
    ctx.output = output;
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

    fclose(output);
    return !ferror(output);
}
