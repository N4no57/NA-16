#include "irPrinter.h"

typedef struct IRctx {
    IRFunction *function;
    IRBasicBlock *block;

    FILE *output;
} IRctx;

static const char *ctype_to_ir_str[] = {
    [CTYPE_CHAR] = "i8",
    [CTYPE_SHORT] = "i16",
    [CTYPE_INT] = "i32",
    [CTYPE_LONG] = "i64",
    [CTYPE_LONG_LONG] = "i64",
    [CTYPE_SIGNED_CHAR] = "i8",
    [CTYPE_UNSIGNED_CHAR] = "u8",
    [CTYPE_UNSIGNED_SHORT] = "u16",
    [CTYPE_UNSIGNED_INT] = "u32",
    [CTYPE_UNSIGNED_LONG] = "u64",
    [CTYPE_UNSIGNED_LONG_LONG] = "u64",
    [CTYPE_FLOAT] = "float",
    [CTYPE_DOUBLE] = "double",
    [CTYPE_LONG_DOUBLE] = "double",
    [CTYPE_BOOL] = "i1",
    [CTYPE_POINTER] = "ptr"
};

static Error emit_value(FILE *output, const IRValue *value) {
    if (value->kind != IR_VALUE_LABEL) fprintf(output, "%s ", ctype_to_ir_str[value->type->kind]);

    switch (value->kind) {
        case IR_VALUE_INTEGER_CONSTANT: {
            fprintf(output, "%llu", value->data.integer_constant);
        } return ERROR_OK;
        case IR_VALUE_TEMPORARY: {
            fprintf(output, "%%%llu", value->data.temporary);
        } return ERROR_OK;
        case IR_VALUE_LABEL: {
            fprintf(output, "%s", value->data.label);
        } return ERROR_OK;
        default:
            break;
    }

    return ERROR_INTERNAL;
}

static Error emit_return(FILE *output, const IRInstruction *inst) {
    if (!inst->data.return_instruction.has_value) {
        fprintf(output, "\n\t\tret");
        return ERROR_OK;
    }

    const IRValue *value = &inst->data.return_instruction.value;
    fprintf(output, "\n\t\tret ");
    return emit_value(output, value);;
}

static Error emit_instruction(IRctx *ctx, const IRInstruction *inst) {
    FILE *output = ctx->output;

    switch (inst->kind) {
        case IR_INSTRUCTION_CONSTANT:
            break;
        case IR_INSTRUCTION_LOAD: {
            fprintf(output, "\n\t\tload ");
            emit_value(output, &inst->data.load_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.address);
        } return ERROR_OK;
        case IR_INSTRUCTION_STORE: {
            fprintf(output, "\n\t\tstore ");
            emit_value(output, &inst->data.store_instruction.address);
            fprintf(output, ", ");
            emit_value(output, &inst->data.load_instruction.result);
        } return ERROR_OK;
        case IR_INSTRUCTION_ALLOCATE: {
            fprintf(output, "\n\t\talloc ");
            emit_value(output, &inst->data.allocate_instruction.address);
        } return ERROR_OK;
        case IR_INSTRUCTION_ADDRESS:
            break;
        case IR_INSTRUCTION_NEGATE: {
            fprintf(output, "\n\t\tmov ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);

            fprintf(output, "\n\t\tneg ");
            emit_value(output, &inst->data.binary_instruction.result);
        } return ERROR_OK;
        case IR_INSTRUCTION_BITWISE_NOT:
        case IR_INSTRUCTION_LOGICAL_NOT:
            break;
        case IR_INSTRUCTION_ADD: {
            fprintf(output, "\n\t\tadd ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
        } return ERROR_OK;
        case IR_INSTRUCTION_SUBTRACT: {
            fprintf(output, "\n\t\tsub ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
        } return ERROR_OK;
        case IR_INSTRUCTION_MULTIPLY: {
            fprintf(output, "\n\t\tmul ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
        } return ERROR_OK;
        case IR_INSTRUCTION_DIVIDE: {
            fprintf(output, "\n\t\tdiv ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
        } return ERROR_OK;
        case IR_INSTRUCTION_MODULO:
        case IR_INSTRUCTION_BITWISE_AND:
        case IR_INSTRUCTION_BITWISE_OR:
        case IR_INSTRUCTION_BITWISE_XOR:
        case IR_INSTRUCTION_SHIFT_LEFT:
        case IR_INSTRUCTION_SHIFT_RIGHT:
            break;
        case IR_INSTRUCTION_EQUAL: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\te");
        } return ERROR_OK;
        case IR_INSTRUCTION_NOT_EQUAL: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\tne");
        } return ERROR_OK;
        case IR_INSTRUCTION_LESS_THAN: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\tlt");
        } return ERROR_OK;
        case IR_INSTRUCTION_LESS_EQUAL: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\tlte");
        } return ERROR_OK;
        case IR_INSTRUCTION_GREATER_THAN: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\tgt");
        } return ERROR_OK;
        case IR_INSTRUCTION_GREATER_EQUAL: {
            fprintf(output, "\n\t\tcmp ");
            emit_value(output, &inst->data.binary_instruction.result);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.lhs);
            fprintf(output, ", ");
            emit_value(output, &inst->data.binary_instruction.rhs);
            fprintf(output, "\tgte");
        } return ERROR_OK;
        case IR_INSTRUCTION_CAST:
            break;
        case IR_INSTRUCTION_JUMP: {
            fprintf(output, "\n\t\tjmp ");
            fprintf(output, ".%s_L%d", ctx->function->name, inst->data.jump_instruction.target);
        } return ERROR_OK;
        case IR_INSTRUCTION_BRANCH: {
            fprintf(output, "\n\t\tj ");
            emit_value(output, &inst->data.branch_instruction.condition);
            fprintf(output, ", .%s_L%d, ", ctx->function->name, inst->data.branch_instruction.true_target);
            fprintf(output, ".%s_L%d", ctx->function->name, inst->data.branch_instruction.false_target);
        } return ERROR_OK;
        case IR_INSTRUCTION_CALL: {
            fprintf(output, "\n\t\tcall ");
            emit_value(output, &inst->data.call_instruction.callee);
            fprintf(output, "(");
            for (u64 i = 0; i < inst->data.call_instruction.argument_count; i++) {
                emit_value(output, &inst->data.call_instruction.arguments[i]);
                if (i != inst->data.call_instruction.argument_count - 1) {
                    fprintf(output, ", ");
                }
            }
            fprintf(output, ") -> ");
            emit_value(output, &inst->data.call_instruction.result);
        } return ERROR_OK;
        case IR_INSTRUCTION_RETURN:
            return emit_return(output, inst);
        default:
            break;
    }

    return ERROR_INTERNAL;
}

static Error emit_basic_block(IRctx *ctx) {
    const IRBasicBlock *block = ctx->block;

    for (size_t i = 0; i < block->instructions.length; i++) {
        const Error code = emit_instruction(ctx, &((IRInstruction *)block->instructions.data)[i]);
        if (code != ERROR_OK) return code;
    }

    return ERROR_OK;
}

static Error emit_function(IRctx *ctx) {
    if (ctx == nullptr || ctx->function == nullptr) return ERROR_NULL_POINTER;
    FILE *output = ctx->output;
    const IRFunction *function = ctx->function;

    fprintf(output, "function %s(", function->name);
    for (size_t i = 0; i < function->parameters.length; i++) {
        emit_value(output, &((IRDeclaration *)function->parameters.data)[i].value);
        if (i != function->parameters.length - 1) fprintf(output, ", ");
    }
    fprintf(output, ") {");

    for (size_t i = 0; i < function->blocks.length; i++) {
        IRBasicBlock *block = (IRBasicBlock *)function->blocks.data + i;
        fprintf(output, "\n\t.%s_L%d:", function->name, block->id);

        ctx->block = block;
        const Error code = emit_basic_block(ctx);
        if (code != ERROR_OK) return code;
    }
    fprintf(output, "\n}");

    return ERROR_OK;
}


Error emit_ir(FILE *output, IRModule *module) {
    IRctx ctx = {
        .function = nullptr,
        .block = nullptr,
        .output = output
    };

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
        ctx.function = &((IRFunction *)module->IRFunctions.data)[i];
        const Error code = emit_function(&ctx);
        if (code != ERROR_OK) return code;

        if (i != module->IRFunctions.length - 1) {
            fprintf(output, "\n\n");
        }
    }

    return ERROR_OK;
}
