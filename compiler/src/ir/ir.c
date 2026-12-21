#include "ir.h"

#include <stdlib.h>
#include <string.h>

typedef struct IRSymbol {
    CToken name;
    const CType *type;
    IRValue value; // storage location
    StorageClass storage_class;
} IRSymbol;

typedef struct SymbolFrame {
    Vector symbols; // IRSymbol
} SymbolFrame;

typedef struct LoweringContext {
    IRModule *module;
    IRFunction *function;
    IRBasicBlock *block;

    // Symbol resolution
    Vector symbol_stack; // symbol frame

    // Temporary value generation
    IRValueID next_temp;
} LoweringContext;

static Error getSymbol(LoweringContext *ctx, const char *name, IRSymbol **result) {
    for (u64 i = ctx->symbol_stack.length; i-- > 0;) {
        SymbolFrame *frame = &((SymbolFrame *)ctx->symbol_stack.data)[i];
        for (u64 j = 0; j < frame->symbols.length; j++) {
            IRSymbol *symbol = &((IRSymbol *)frame->symbols.data)[j];
            if (strcmp(name, symbol->name.data.string_or_character.str) == 0) {
                *result = symbol;
                return ERROR_OK;
            }
        }
    }

    *result = nullptr;
    return ERROR_NOT_FOUND;
}

static IRValueID get_temp(LoweringContext *ctx) {
    return ctx->next_temp++;
}

static constexpr IRInstructionKind bin_op_to_instruction[] = {
    [BIN_OP_MULTIPLY] = IR_INSTRUCTION_MULTIPLY,
    [BIN_OP_DIVIDE] = IR_INSTRUCTION_DIVIDE,
    [BIN_OP_MOD] = IR_INSTRUCTION_MODULO,
    [BIN_OP_ADD] = IR_INSTRUCTION_ADD,
    [BIN_OP_SUBTRACT] = IR_INSTRUCTION_SUBTRACT,
    [BIN_OP_SHIFT_LEFT] = IR_INSTRUCTION_SHIFT_LEFT,
    [BIN_OP_SHIFT_RIGHT] = IR_INSTRUCTION_SHIFT_RIGHT,
    [BIN_OP_LESS] = IR_INSTRUCTION_LESS_THAN,
    [BIN_OP_GREATER] = IR_INSTRUCTION_GREATER_THAN,
    [BIN_OP_LESS_OR_EQUAL] = IR_INSTRUCTION_LESS_EQUAL,
    [BIN_OP_GREATER_OR_EQUAL] = IR_INSTRUCTION_GREATER_EQUAL,
    [BIN_OP_EQUAL] = IR_INSTRUCTION_EQUAL,
    [BIN_OP_NOT_EQUAL] = IR_INSTRUCTION_NOT_EQUAL,
    [BIN_OP_BITWISE_AND] = IR_INSTRUCTION_BITWISE_AND,
    [BIN_OP_EXCLUSIVE_OR] = IR_INSTRUCTION_BITWISE_XOR,
    [BIN_OP_INCLUSIVE_OR] = IR_INSTRUCTION_BITWISE_OR,
    [BIN_OP_LOGICAL_AND] = 0x404,
    [BIN_OP_LOGICAL_OR] = 0x404,
    [BIN_OP_COMMA] = 0x404
};

static constexpr IRInstructionKind invert_cond[IR_INSTRUCTION_COUNT] = {
    [IR_INSTRUCTION_GREATER_EQUAL] = IR_INSTRUCTION_LESS_THAN,
    [IR_INSTRUCTION_LESS_EQUAL] = IR_INSTRUCTION_GREATER_THAN,
    [IR_INSTRUCTION_GREATER_THAN] = IR_INSTRUCTION_LESS_EQUAL,
    [IR_INSTRUCTION_LESS_THAN] = IR_INSTRUCTION_GREATER_EQUAL,
    [IR_INSTRUCTION_NOT_EQUAL] = IR_INSTRUCTION_EQUAL,
    [IR_INSTRUCTION_EQUAL] = IR_INSTRUCTION_NOT_EQUAL
};

static constexpr IRInstructionKind is_cond[IR_INSTRUCTION_COUNT] = {
    [IR_INSTRUCTION_GREATER_EQUAL] = true,
    [IR_INSTRUCTION_LESS_EQUAL] = true,
    [IR_INSTRUCTION_GREATER_THAN] = true,
    [IR_INSTRUCTION_LESS_THAN] = true,
    [IR_INSTRUCTION_NOT_EQUAL] = true,
    [IR_INSTRUCTION_EQUAL] = true
};

static constexpr IRInstructionKind op_to_instruction[] = {
    [OP_PREFIX_INCREMENT] = IR_INSTRUCTION_ADD,
    [OP_PREFIX_DECREMENT] = IR_INSTRUCTION_SUBTRACT,
    [OP_POSTFIX_INCREMENT] = IR_INSTRUCTION_ADD,
    [OP_POSTFIX_DECREMENT] = IR_INSTRUCTION_SUBTRACT,
    [OP_AMPERSAND] = IR_INSTRUCTION_ADDRESS,
    [OP_ASTERISK] = 0x120, // TODO later
    [OP_PLUS] = 0x404,
    [OP_MINUS] = IR_INSTRUCTION_NEGATE,
    [OP_BITWISE_NOT] = IR_INSTRUCTION_BITWISE_NOT,
    [OP_LOGICAL_NOT] = IR_INSTRUCTION_LOGICAL_NOT,
    [OP_CAST] = IR_INSTRUCTION_CAST
};

static constexpr IRInstructionKind tok_to_assign[C_TOKEN_COUNT] = {
    [C_TOKEN_MULTIPLY_ASSIGN] = IR_INSTRUCTION_MULTIPLY,
    [C_TOKEN_DIVIDE_ASSIGN] = IR_INSTRUCTION_DIVIDE,
    [C_TOKEN_REMAINDER_ASSIGN] = IR_INSTRUCTION_MODULO,
    [C_TOKEN_ADD_ASSIGN] = IR_INSTRUCTION_ADD,
    [C_TOKEN_SUBTRACT_ASSIGN] = IR_INSTRUCTION_SUBTRACT,
    [C_TOKEN_SHIFT_LEFT_ASSIGN] = IR_INSTRUCTION_SHIFT_LEFT,
    [C_TOKEN_SHIFT_RIGHT_ASSIGN] = IR_INSTRUCTION_SHIFT_RIGHT,
    [C_TOKEN_AND_ASSIGN] = IR_INSTRUCTION_BITWISE_AND,
    [C_TOKEN_XOR_ASSIGN] = IR_INSTRUCTION_BITWISE_XOR,
    [C_TOKEN_OR_ASSIGN] = IR_INSTRUCTION_BITWISE_OR,
};

static Error destroy_block(IRBasicBlock *block) {
    return vector_destroy(&block->instructions);
}

static Error destroy_function(IRFunction *function) {
    if (function->name) free(function->name);

    for (size_t i = 0; i < function->blocks.length; i++) {
        const Error code = destroy_block(&((IRBasicBlock *)function->blocks.data)[i]);
        if (code != ERROR_OK) return code;
    }

    return vector_destroy(&function->blocks);
}

Error destroy_module(IRModule *module) {
    Error code = vector_destroy(&module->IRDeclarations); // TODO this gonna be more complex later
    if (code != ERROR_OK) return code;

    for (size_t i = 0; i < module->IRFunctions.length; i++) {
         code = destroy_function(&((IRFunction *)module->IRFunctions.data)[i]);
        if (code != ERROR_OK) return code;
    }
    return vector_destroy(&module->IRFunctions);
}

static Error get_var_name(Declarator *top, Declarator **result) {
    Declarator *name = top;
    while (1) {
        if (name->kind == DECL_IDENTIFIER) break;

        if (name->kind == DECL_FUNCTION) {
            name = name->function.inner;
            continue;
        }

        if (name->kind == DECL_ARRAY) {
            name = name->array.inner;
            continue;
        }

        if (name->kind == DECL_POINTER) {
            name = name->pointer.inner;
            continue;
        }

        if (name->kind == DECL_ABSTRACT) {
            return ERROR_INTERNAL; // PANIC cus idk what to do with this
        }

        return ERROR_OUT_OF_RANGE;
    }

    *result = name;
    return ERROR_OK;
}

static const CType *specifier_to_ctype(const DeclarationSpecifiers *specifiers) {
    if (specifiers == nullptr) return nullptr;

    const unsigned s = specifiers->type_specifiers;

    const bool is_void     = (s & TYPE_SPEC_VOID) != 0;
    const bool is_char     = (s & TYPE_SPEC_CHAR) != 0;
    const bool is_short    = (s & TYPE_SPEC_SHORT) != 0;
    const bool is_int      = (s & TYPE_SPEC_INT) != 0;
    const bool is_float    = (s & TYPE_SPEC_FLOAT) != 0;
    const bool is_double   = (s & TYPE_SPEC_DOUBLE) != 0;
    const bool is_signed   = (s & TYPE_SPEC_SIGNED) != 0;
    const bool is_unsigned = (s & TYPE_SPEC_UNSIGNED) != 0;

    const unsigned longs = specifiers->long_count;

    // cannot specify both signed and unsigned
    if (is_signed && is_unsigned) {
        return nullptr;
    }

    if (is_void) {
        if (s != TYPE_SPEC_VOID || longs != 0) {
            return nullptr;
        }

        return ctype_builtin(CTYPE_VOID);
    }

    // char, signed char, unsigned char
    if (is_char) {
        if (is_short || is_int || is_float ||
            is_double || longs != 0) {
            return nullptr;
        }

        if (is_signed) {
            return ctype_builtin(CTYPE_SIGNED_CHAR);
        }

        if (is_unsigned) {
            return ctype_builtin(CTYPE_UNSIGNED_CHAR);
        }

        return ctype_builtin(CTYPE_CHAR);
    }

    // float
    if (is_float) {
        if (is_signed || is_unsigned || is_short ||
            is_double || longs != 0 || is_int) {
            return nullptr;
        }

        return ctype_builtin(CTYPE_FLOAT);
    }

    // double / long double
    if (is_double) {
        if (is_signed || is_unsigned || is_short ||
            is_float || is_int || longs > 1) {
            return nullptr;
        }

        if (longs == 1) {
            return ctype_builtin(CTYPE_LONG_DOUBLE);
        }

        return ctype_builtin(CTYPE_DOUBLE);
    }

    // Integer types.
    if (is_short) {
        if (longs != 0) {
            return nullptr;
        }

        return ctype_builtin(
            is_unsigned ? CTYPE_UNSIGNED_SHORT : CTYPE_SHORT
        );
    }

    if (longs == 2) {
        return ctype_builtin(
            is_unsigned
                ? CTYPE_UNSIGNED_LONG_LONG
                : CTYPE_LONG_LONG
        );
    }

    if (longs == 1) {
        return ctype_builtin(
            is_unsigned
                ? CTYPE_UNSIGNED_LONG
                : CTYPE_LONG
        );
    }

    return ctype_builtin(
        is_unsigned
            ? CTYPE_UNSIGNED_INT
            : CTYPE_INT
    );
}

static CTypeKind intsuf_to_ctype(IntegerSuffix suffix) {
    switch (suffix.length) {
        case INTEGER_SUFFIX_LENGTH_NONE:
            return suffix.is_unsigned ? CTYPE_UNSIGNED_INT : CTYPE_INT;
        case INTEGER_SUFFIX_LENGTH_LONG:
            return suffix.is_unsigned ? CTYPE_UNSIGNED_LONG : CTYPE_LONG;
        case INTEGER_SUFFIX_LENGTH_LONG_LONG:
            return suffix.is_unsigned ? CTYPE_UNSIGNED_LONG_LONG : CTYPE_LONG_LONG;
    }

    return CTYPE_NONE;
}

static Error generate_branch(
    LoweringContext *ctx,
    IRBasicBlock *block,
    const IRBlockID true_target,
    const IRBlockID false_target,
    const IRValue val
) {
    IRInstruction *cond_inst = &((IRInstruction *)block->instructions.data)[block->instructions.length-1];
    if (block->instructions.length > 0 && is_cond[cond_inst->kind]) {
        cond_inst->kind = invert_cond[cond_inst->kind]; // invert comparison
    } else {
        const IRInstruction cmp = {
            .kind = invert_cond[IR_INSTRUCTION_GREATER_THAN],
            // .source_span = ,
            .data.binary_instruction = {
                .lhs = val,
                .rhs = {
                    .kind = IR_VALUE_INTEGER_CONSTANT,
                    .type = val.type,
                    .data.integer_constant = 0
                },
                .result = {
                    .kind = IR_VALUE_TEMPORARY,
                    .type = ctype_builtin(CTYPE_BOOL),
                    .data.temporary = get_temp(ctx)
                }
            }
        };

        const Error code = vector_push(&block->instructions, &cmp);
        if (code != ERROR_OK) return code;

        cond_inst = &((IRInstruction *)block->instructions.data)[block->instructions.length-1];
    }

    const IRInstruction branch = {
        .kind = IR_INSTRUCTION_BRANCH,
        // .source_span = ,
        .data.branch_instruction = {
            .condition = cond_inst->data.binary_instruction.result,
            .true_target = false_target,    // this may be confusing but I inverted the comparison so true and false
            .false_target = true_target     // are inverse
        }
    };

    const Error code = vector_push(&block->instructions, &branch);
    if (code != ERROR_OK) return code;

    block->terminated = true;
    return ERROR_OK;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
///
/// AST -> IR lowerer
///
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

static Error lower_expression(LoweringContext *ctx, const Expr *expression, IRValue *result);
static Error lower_statement(LoweringContext *ctx, const Statement *statement, bool extend_frame);
static Error lower_compound_statement(LoweringContext *ctx, const Statement *statement);
static Error lower_declaration(LoweringContext *ctx, const Declaration *declaration);

static Error lower_lvalue(LoweringContext *ctx, const Expr *expression, IRValue *address) {
    switch (expression->kind) {
        case EXPR_IDENTIFIER: {
            IRSymbol *symbol;
            getSymbol(ctx, expression->identifier.name.data.string_or_character.str, &symbol);

            *address = symbol->value;
        } return ERROR_OK;
        case EXPR_UNARY: // TODO lower unary dereference
        case EXPR_SUBSCRIPT: // TODO lower subscript address
        case EXPR_MEMBER: // TODO lower member address
            return ERROR_NOT_IMPLEMENTED;
        default:
            return ERROR_INTERNAL;
    }
}

static Error lower_assign(LoweringContext *ctx, const Expr *expression, IRValue *result) {
    IRValue lhs;
    IRValue rhs;
    lower_lvalue(ctx, expression->binary.left, &lhs);
    lower_expression(ctx, expression->binary.right, &rhs);

    if (expression->binary.op_tok.kind != C_TOKEN_ASSIGN) {
        // TODO special handling of *=, /=, %=, -=, +=, <<=, >>=, &=, ^=, |=
        IRInstruction instruction = {
            .kind = IR_INSTRUCTION_LOAD,
            // .source_span = ,
            .data.load_instruction = {
                .address = lhs,
                .result = {
                    .kind = IR_VALUE_TEMPORARY,
                    .type = lhs.type, // TODO
                    .data.temporary = get_temp(ctx)
                }
            }
        };

        IRValue loaded_var = instruction.data.load_instruction.result;
        IRInstructionKind kind = tok_to_assign[expression->binary.op_tok.kind];
        vector_push(&ctx->block->instructions, &instruction);
        instruction = (IRInstruction){
            .kind = kind,
            // .source_span = ,
            .data.binary_instruction = {
                .lhs = loaded_var,
                .rhs = rhs,
                .result =  {
                    .kind = IR_VALUE_TEMPORARY,
                    .type = rhs.type,
                    .data.temporary = get_temp(ctx)
                }
            }
        };

        vector_push(&ctx->block->instructions, &instruction);
        rhs = instruction.data.binary_instruction.result;
    }

    IRInstruction instruction = {
        .kind = IR_INSTRUCTION_STORE,
        // .source_span = ,
        .data.store_instruction = {
            .address = lhs,
            .value = rhs
        }
    };

    vector_push(&ctx->block->instructions, &instruction);
    *result = lhs;
    return ERROR_OK;
}

static Error lower_unary(LoweringContext *ctx, const Expr *expression, IRValue *result) {
    Error code;
    IRInstruction instruction = {0};
    instruction.kind = op_to_instruction[expression->unary.op];

    if (instruction.kind == IR_INSTRUCTION_ADD || instruction.kind == IR_INSTRUCTION_SUBTRACT) {
        IRInstruction load = {
            .kind = IR_INSTRUCTION_LOAD,
            // .source_span = ,
            .data.load_instruction = {
                .result = {
                    .kind = IR_VALUE_TEMPORARY,
                    .data.temporary = get_temp(ctx)
                }
            }
        };

        code = lower_lvalue(ctx, expression->unary.operand, &load.data.load_instruction.address);
        if (code != ERROR_OK) return code;

        load.data.load_instruction.result.type = load.data.load_instruction.address.type; //! TODO fix the fact that ts using pointer to base type
        code = vector_push(&ctx->block->instructions, &load);
        if (code != ERROR_OK) return code;

        instruction.data.binary_instruction.lhs = load.data.load_instruction.result;
        instruction.data.binary_instruction.rhs = (IRValue){
            .kind = IR_VALUE_INTEGER_CONSTANT, // TODO
            .type = instruction.data.binary_instruction.lhs.type,
            .data.integer_constant = 1
        };

        instruction.data.binary_instruction.result = (IRValue){
            .kind = IR_VALUE_TEMPORARY,
            .type = instruction.data.binary_instruction.lhs.type,
            .data.temporary = get_temp(ctx)
        };

        code = vector_push(&ctx->block->instructions, &instruction);
        if (code != ERROR_OK) return code;

        IRValue value = instruction.data.binary_instruction.result;
        instruction = (IRInstruction){
            .kind = IR_INSTRUCTION_STORE,
            // .source_span = ,
            .data.store_instruction = {
                .address = load.data.load_instruction.address,
                .value = value
            }
        };

        code = vector_push(&ctx->block->instructions, &instruction);
        if (code != ERROR_OK) return code;

        *result = instruction.data.store_instruction.value;
        if (expression->unary.op == OP_POSTFIX_DECREMENT || expression->unary.op == OP_POSTFIX_INCREMENT) *result = load.data.load_instruction.result;

        return ERROR_OK;
    }

    code = lower_expression(ctx, expression->unary.operand, &instruction.data.binary_instruction.lhs);
    if (code != ERROR_OK) return code;

    instruction.data.binary_instruction.result = (IRValue){
        .kind = IR_VALUE_TEMPORARY,
        .type = instruction.data.binary_instruction.lhs.type,
        .data.temporary = get_temp(ctx)
    };

    code = vector_push(&ctx->block->instructions, &instruction);
    if (code != ERROR_OK) return code;

    *result = instruction.data.binary_instruction.result;
    return ERROR_OK;
}

static Error lower_expression(LoweringContext *ctx, const Expr *expression, IRValue *result) {
    Error code;

    switch (expression->kind) {
        case EXPR_CONSTANT: {
            if (expression->constant.kind != CONSTANT_INTEGER) {
                return ERROR_NOT_IMPLEMENTED;
            }

            *result = (IRValue){
                .kind = IR_VALUE_INTEGER_CONSTANT,
                .type = ctype_builtin(intsuf_to_ctype(expression->constant.integer.suffix)),
                .data.integer_constant = expression->constant.integer.unsigned_int,
            };
        } return ERROR_OK;
        case EXPR_IDENTIFIER: {
            IRSymbol *symbol;
            code = getSymbol(ctx, expression->identifier.name.data.string_or_character.str, &symbol);
            if (code != ERROR_OK) return code;

            IRInstruction instruction = {
                .kind = IR_INSTRUCTION_LOAD
            };

            instruction.data.load_instruction.address = symbol->value;
            instruction.data.load_instruction.result.kind = IR_VALUE_TEMPORARY;
            instruction.data.load_instruction.result.type = instruction.data.load_instruction.address.type; //! TODO fix the fact that ts using pointer to base type
            instruction.data.load_instruction.result.data.temporary = get_temp(ctx);
            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;

            *result = instruction.data.load_instruction.result;
        } return ERROR_OK;
        case EXPR_BINARY: {
            IRInstruction instruction = {0};
            instruction.kind = bin_op_to_instruction[expression->binary.op];

            code = lower_expression(ctx, expression->binary.left, &instruction.data.binary_instruction.lhs);
            if (code != ERROR_OK) return code;

            code = lower_expression(ctx, expression->binary.right, &instruction.data.binary_instruction.rhs);
            if (code != ERROR_OK) return code;

            instruction.data.binary_instruction.result = (IRValue){
                .kind = IR_VALUE_TEMPORARY,
                .type = is_cond[instruction.kind] ? ctype_builtin(CTYPE_BOOL) : instruction.data.binary_instruction.lhs.type,
                .data.temporary = get_temp(ctx)
            };

            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;

            *result = instruction.data.binary_instruction.result;
        } return ERROR_OK;
        case EXPR_UNARY: {
            code = lower_unary(ctx, expression, result);
        } return code;
        case EXPR_CALL: {
            IRSymbol *func_sym;
            code = getSymbol(ctx, expression->function_call.name->identifier.name.data.string_or_character.str, &func_sym);
            if (code != ERROR_OK) return code;

            IRValue *args = malloc(expression->function_call.argument_count * sizeof(IRValue));
            if (!args) return ERROR_ALLOCATION_FAILED;

            for (u64 i = 0; i < expression->function_call.argument_count; i++) {
                code = lower_expression(ctx, expression->function_call.args[i], &args[i]);
                if (code != ERROR_OK) return code;
            }

            bool has_result = func_sym->type->kind == CTYPE_VOID ? false : true;

            IRValue callee = {
                .kind = IR_VALUE_LABEL,
                .type = func_sym->type,
                .data.label = func_sym->name.data.string_or_character.str
            };

            IRValue func_res = {
                .kind = IR_VALUE_TEMPORARY,
                .type = func_sym->type,
                .data.temporary = has_result ? get_temp(ctx) : 0
            };

            IRInstruction instruction = {
                .kind = IR_INSTRUCTION_CALL,
                // .source_span = ,
                .data.call_instruction = {
                    .callee = callee,
                    .arguments = args,
                    .argument_count = expression->function_call.argument_count,
                    .result = has_result ? func_res : (IRValue){0},
                    .has_result = has_result
                }
            };

            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;

            *result = func_res;
        } return ERROR_OK;
        case EXPR_SUBSCRIPT:
        case EXPR_MEMBER:
            return ERROR_NOT_IMPLEMENTED;
        case EXPR_ASSIGN: {
            code = lower_assign(ctx, expression, result);
        } return code;
        case EXPR_CONDITIONAL:
        case EXPR_CAST:
            return ERROR_NOT_IMPLEMENTED;
        default:
            break;
    }

    return ERROR_INTERNAL;
}

static Error lower_jump_statement(LoweringContext *ctx, const JumpStatement *statement) {
    IRBasicBlock *block = ctx->block;
    Error code;

    IRInstruction instruction = {
        .kind = IR_INSTRUCTION_RETURN,
        .data.return_instruction = {
            .has_value = statement->data.return_statement.expression != nullptr
        }
    };

    switch (statement->kind) {
        case JUMP_STATEMENT_RETURN:
            if (statement->data.return_statement.expression != nullptr) {
                code = lower_expression(ctx, statement->data.return_statement.expression, &instruction.data.return_instruction.value);
                if (code != ERROR_OK) return code;
            }
            code = vector_push(&block->instructions, &instruction);
            if (code != ERROR_OK) return code;
            block->terminated = true;
            return ERROR_OK;
        case JUMP_STATEMENT_GOTO: // TODO
        case JUMP_STATEMENT_CONTINUE:
        case JUMP_STATEMENT_BREAK:
            return ERROR_NOT_IMPLEMENTED;
        default:
            break;
    }

    return ERROR_INTERNAL;
}

static Error lower_selection_statement(LoweringContext *ctx, const SelectionStatement *statement) {
    IRBasicBlock *block = ctx->block;
    Error code;

    switch (statement->kind) {
        case SELECTION_IF: {
            IRValue conditional;
            code = lower_expression(ctx, statement->if_stmt.conditional, &conditional);
            if (code != ERROR_OK) return code;

            block->terminated = true;
            IRBlockID tbID = (IRBlockID)ctx->function->blocks.length;
            IRBasicBlock true_block = {
                .id = tbID,
                .terminated = false
            };
            vector_init(&true_block.instructions, sizeof(IRInstruction));
            vector_push(&ctx->function->blocks, &true_block);

            ctx->block = (IRBasicBlock *)ctx->function->blocks.data + true_block.id;
            lower_statement(ctx, statement->if_stmt.then_branch, false);

            if (!ctx->block->terminated) {
                // the true block is the block that gets executed if the condition is true ya?
                // if this block doesn't terminate on its own then its fine as it will just fall into the false block
                // except if there is also else block if there is else block then true block need instruction to go to
                // else block
            }

            IRBlockID false_ID = 0;
            if (statement->if_stmt.else_branch) {
                IRBasicBlock else_block = {
                    .id = (IRBlockID)ctx->function->blocks.length,
                    .terminated = false
                };
                vector_init(&else_block.instructions, sizeof(IRInstruction));
                vector_push(&ctx->function->blocks, &else_block);

                ctx->block = (IRBasicBlock *)ctx->function->blocks.data + else_block.id;
                lower_statement(ctx, statement->if_stmt.else_branch, false);

                false_ID = else_block.id;
            }

            false_ID = statement->if_stmt.else_branch ? false_ID : (IRBlockID)ctx->function->blocks.length;
            IRBasicBlock false_block = {
                .id = (IRBlockID)ctx->function->blocks.length,
                .terminated = false
            };
            vector_init(&false_block.instructions, sizeof(IRInstruction));
            vector_push(&ctx->function->blocks, &false_block);

            if (statement->if_stmt.else_branch) {
                IRBasicBlock *tb_ptr = (IRBasicBlock *)ctx->function->blocks.data + tbID;
                if (!tb_ptr->terminated) {
                    tb_ptr->terminated = true;
                    IRInstruction terminate_true_block = {
                        .kind = IR_INSTRUCTION_JUMP,
                        // .source_span = ,
                        .data.jump_instruction = {
                            .target = false_block.id
                        }
                    };

                    vector_push(&tb_ptr->instructions, &terminate_true_block);
                }

                if (!ctx->block->terminated) {
                    // no extra blocks or return statement came in
                    // terminate since false block still exists
                    ctx->block->terminated = true;
                }
            }

            ctx->block = (IRBasicBlock *)ctx->function->blocks.data + false_block.id;
            generate_branch(ctx, block, true_block.id, false_ID, conditional);
        } return ERROR_OK;
        case SELECTION_SWITCH:
            return ERROR_NOT_IMPLEMENTED;
        default:
            break;
    }

    return ERROR_INTERNAL;
}

static Error lower_iteration_statement(LoweringContext *ctx, const IterationStatement *statement) {
    Error code;

    ctx->block->terminated = true; // since this block will just drop through
    if (statement->kind == ITERATION_WHILE) {
        IRBasicBlock body = {0};
        IRBasicBlock condition = {0};
        code = vector_init(&body.instructions, sizeof(IRInstruction));
        if (code != ERROR_OK) return code;

        code = vector_init(&condition.instructions, sizeof(IRInstruction));
        if (code != ERROR_OK) return code;

        if (statement->while_loop.do_while) {
            // body then condition
            if (ctx->block->instructions.length != 0) {
                body.id = (IRBlockID)ctx->function->blocks.length;
                code = vector_push(&ctx->function->blocks, &body);
                if (code != ERROR_OK) return code;

                ctx->block = (IRBasicBlock *)ctx->function->blocks.data + body.id;
            } else {
                code = destroy_block(&body);
                if (code != ERROR_OK) return code;

                body = *ctx->block;
            }

            code = lower_statement(ctx, statement->while_loop.body, false);
            if (code != ERROR_OK) return code;

            condition.id = (IRBlockID)ctx->function->blocks.length;
            code = vector_push(&ctx->function->blocks, &condition);
            if (code != ERROR_OK) return code;

            IRValue cond;
            ctx->block = (IRBasicBlock *)ctx->function->blocks.data + condition.id;
            code = lower_expression(ctx, statement->while_loop.condition, &cond);
            if (code != ERROR_OK) return code;

            // condition jump back to body
            code = generate_branch(ctx, ctx->block, body.id, (IRBlockID)ctx->function->blocks.length, cond);
        } else {
            // condition then body
            if (ctx->block->instructions.length != 0) {
                condition.id = (IRBlockID)ctx->function->blocks.length;
                code = vector_push(&ctx->function->blocks, &condition);
                if (code != ERROR_OK) return code;

                ctx->block = (IRBasicBlock *)ctx->function->blocks.data + condition.id;
            } else {
                code = destroy_block(&condition);
                if (code != ERROR_OK) return code;

                condition = *ctx->block;
            }

            IRValue cond;
            ctx->block = (IRBasicBlock *)ctx->function->blocks.data + condition.id;
            code = lower_expression(ctx, statement->while_loop.condition, &cond);
            if (code != ERROR_OK) return code;

            ctx->block->terminated = true; // since condition block will fall through to body block
            body.id = (IRBlockID)ctx->function->blocks.length;
            code = vector_push(&ctx->function->blocks, &body);
            if (code != ERROR_OK) return code;

            ctx->block = (IRBasicBlock *)ctx->function->blocks.data + body.id;
            code = lower_statement(ctx, statement->while_loop.body, false);
            if (code != ERROR_OK) return code;

            // body jump back to condition
            IRInstruction instruction = {
                .kind = IR_INSTRUCTION_JUMP,
                // .source_span = ,
                .data.jump_instruction = {
                    .target = condition.id
                }
            };

            ctx->block->terminated = true;
            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;

            // condition jump to after loop
            code = generate_branch(ctx, (IRBasicBlock *)ctx->function->blocks.data + condition.id, body.id, (IRBlockID)ctx->function->blocks.length, cond);
            if (code != ERROR_OK) return code;
        }

        IRBasicBlock after_loop = {
            .id = (IRBlockID)ctx->function->blocks.length,
            .terminated = false
        };

        code = vector_init(&after_loop.instructions, sizeof(IRInstruction));
        if (code != ERROR_OK) return code;

        code = vector_push(&ctx->function->blocks, &after_loop);
        if (code != ERROR_OK) return code;

        ctx->block = (IRBasicBlock *)ctx->function->blocks.data + after_loop.id;
        return ERROR_OK;
    }

    // for loop
    // create new symbol frame
    {
        SymbolFrame frame = {0};
        code = vector_init(&frame.symbols, sizeof(IRSymbol));
        if (code != ERROR_OK) return code; // TODO cleanup

        code = vector_push(&ctx->symbol_stack, &frame);
        if (code != ERROR_OK) return code; // TODO cleanup
    }

    // handle for loop cond pieces
    if (statement->for_loop.expr1.declaration) {
        if (statement->for_loop.declaration) {
            code = lower_declaration(ctx, statement->for_loop.expr1.declaration);
            if (code != ERROR_OK) return code;
        } else {
            IRValue discard;
            code = lower_expression(ctx, statement->for_loop.expr1.expr, &discard);
            if (code != ERROR_OK) return code;
        }
    }

    IRBlockID cond_id = (IRBlockID)ctx->function->blocks.length;
    IRBasicBlock cond_block = {
        .id = cond_id,
        .terminated = false
    };

    code = vector_init(&cond_block.instructions, sizeof(IRInstruction));
    if (code != ERROR_OK) return code;

    code = vector_push(&ctx->function->blocks, &cond_block);
    if (code != ERROR_OK) return code;

    ctx->block = (IRBasicBlock *)ctx->function->blocks.data + cond_block.id;

    if (statement->for_loop.expr2) {
        IRValue conditional;
        code = lower_expression(ctx, statement->for_loop.expr2, &conditional);
        if (code != ERROR_OK) return code;
    }

    IRBasicBlock update = {
        .terminated = false
    };

    code = vector_init(&update.instructions, sizeof(IRInstruction));
    if (code != ERROR_OK) return code;

    // this assumes that the update piece doesn't generate any new blocks
    // since expression lowerin dont do dat we good
    ctx->block = &update;
    if (statement->for_loop.expr3) {
        IRValue discard;
        code = lower_expression(ctx, statement->for_loop.expr3, &discard);
        if (code != ERROR_OK) return code;
    }

    IRBasicBlock body = {
        .id = (IRBlockID)ctx->function->blocks.length,
        .terminated = false
    };

    code = vector_init(&body.instructions, sizeof(IRInstruction));
    if (code != ERROR_OK) return code;

    ctx->block->terminated = true;
    code = vector_push(&ctx->function->blocks, &body);
    if (code != ERROR_OK) return code;

    ctx->block = (IRBasicBlock *)ctx->function->blocks.data + body.id;
    code = lower_statement(ctx, statement->for_loop.body, true);
    ctx->block->terminated = true; // falls through to the update block
    if (code != ERROR_OK) return code;

    IRInstruction loop_start = {
        .kind = IR_INSTRUCTION_JUMP,
        // .source_span = ,
        .data.jump_instruction = {
            .target = cond_block.id
        }
    };

    code = vector_push(&update.instructions, &loop_start);
    if (code != ERROR_OK) return code;

    // update block has correct id and is pushed
    update.id = (IRBlockID)ctx->function->blocks.length;
    code = vector_push(&ctx->function->blocks, &update);
    if (code != ERROR_OK) return code;

    // block for after the loop
    IRBasicBlock after_loop = {
        .id = (IRBlockID)ctx->function->blocks.length,
        .terminated = false
    };

    code = vector_init(&after_loop.instructions, sizeof(IRInstruction));
    if (code != ERROR_OK) return code;

    code = vector_push(&ctx->function->blocks, &after_loop);
    if (code != ERROR_OK) return code;

    IRBasicBlock *cond_block_p = (IRBasicBlock *)ctx->function->blocks.data + cond_block.id;
    code = generate_branch(ctx, cond_block_p, body.id, after_loop.id, (IRValue){0});

    ctx->block = (IRBasicBlock *)ctx->function->blocks.data + after_loop.id;
    return ERROR_OK;
}

static Error lower_statement(LoweringContext *ctx, const Statement *statement, const bool extend_frame) {
    Error code;

    switch (statement->kind) {
        case STATEMENT_COMPOUND: {
            // this is a new scope so push a new symbol frame
            if (!extend_frame) {
                SymbolFrame frame = {0};
                code = vector_init(&frame.symbols, sizeof(IRSymbol));
                if (code != ERROR_OK) return code; // TODO cleanup

                code = vector_push(&ctx->symbol_stack, &frame);
                if (code != ERROR_OK) return code; // TODO cleanup
            }

            code = lower_compound_statement(ctx, statement);
        } return code;
        case STATEMENT_JUMP: {
            code = lower_jump_statement(ctx, &statement->data.jump_statement);
        } return code;
        case STATEMENT_LABELED: // TODO
            return ERROR_NOT_IMPLEMENTED;
        case STATEMENT_EXPRESSION: {
            IRValue discard;
            code = lower_expression(ctx, statement->data.expression_statement, &discard);
        } return code;
        case STATEMENT_SELECTION: {
            code = lower_selection_statement(ctx, &statement->data.selection_statement);
        } return code;
        case STATEMENT_ITERATION: {
            code = lower_iteration_statement(ctx, &statement->data.iteration_statement);
        } return code;
        default:
            return ERROR_INTERNAL;
    }

    return ERROR_OK;
}

static Error lower_compound_statement(LoweringContext *ctx, const Statement *statement) {
    const Vector *stmts = &statement->data.compound_statement.items;
    Error code;

    for (size_t i = 0; i < stmts->length; i++) {
        const BlockItem *item = &((BlockItem *)stmts->data)[i];

        switch (item->kind) {
            case BLOCK_ITEM_STATEMENT: {
                code = lower_statement(ctx, &item->data.statement, false);
                if (code != ERROR_OK) return code;
            } break;
            case BLOCK_ITEM_DECLARATION: {
                code = lower_declaration(ctx, &item->data.declaration);
                if (code != ERROR_OK) return code;
            } break;
        }
    }

    // pop the top symbol frame
    code = vector_pop(&ctx->symbol_stack, nullptr);
    if (code != ERROR_OK) return code; // TODO cleanup

    return ERROR_OK;
}

static Error lower_function_parameters(LoweringContext *ctx, FunctionDefinition *function, IRFunction *func) {
    for (size_t i = 0; i < function->declarator.function.parameter_count; i++) {
        ParameterDeclaration *param = &function->declarator.function.parameters[i];
        const CType *type = specifier_to_ctype(&param->specifiers);

        Declarator *name;
        get_var_name(param->declarator, &name);

        IRSymbol symbol = {
            .name = name->identifier,
            .type = type,
            .storage_class = param->specifiers.storage_class,
            .value = {
                .kind = IR_VALUE_TEMPORARY,
                .type = type,
                .data.temporary = get_temp(ctx)
            }
        };

        IRDeclaration dec = {
            .name = strdup(name->identifier.data.string_or_character.str),
            .value = symbol.value
        };
        vector_push(&func->parameters, &dec);

        // allocate into local space
        symbol.value.data.temporary = get_temp(ctx);

        IRInstruction instruction = {
            .kind = IR_INSTRUCTION_ALLOCATE,
            .data.allocate_instruction = {
                .type = symbol.type,
                .address = symbol.value
            }
        };
        vector_push(&ctx->block->instructions, &instruction);

        instruction = (IRInstruction){
            .kind = IR_INSTRUCTION_STORE,
            .data.store_instruction = {
                .address = symbol.value,
                .value = dec.value
            }
        };
        vector_push(&ctx->block->instructions, &instruction);

        SymbolFrame *frame = &((SymbolFrame *)ctx->symbol_stack.data)[ctx->symbol_stack.length - 1];
        vector_push(&frame->symbols, &symbol);
    }

    return ERROR_OK;
}

static Error lower_function_definition(LoweringContext *ctx, FunctionDefinition *function, IRModule *module) {
    Declarator *func_name;
    get_var_name(&function->declarator, &func_name);

    // check if function already exists
    { // TODO move this to semantic analyser
        const SymbolFrame *frame = &((SymbolFrame *)ctx->symbol_stack.data)[0];
        for (u64 i = 0; i < frame->symbols.length; i++) {
            const IRSymbol *symbol = &((IRSymbol *)frame->symbols.data)[i];
            if (strcmp(func_name->identifier.data.string_or_character.str, symbol->name.data.string_or_character.str) == 0) {
                return ERROR_ALREADY_EXISTS;
            }
        }
    }

    IRFunction func = {
        .name = strdup(func_name->identifier.data.string_or_character.str),
        .source_span = function->body->span,
        .return_type = specifier_to_ctype(&function->specifiers)
    };

    if (!func.name) return ERROR_ALLOCATION_FAILED;

    Error code = vector_init(&func.blocks, sizeof(IRBasicBlock));
    if (code != ERROR_OK) {
        free(func.name);
        return code;
    }

    code = vector_init(&func.parameters, sizeof(IRDeclaration));
    if (code != ERROR_OK) {
        free(func.name);
        return code;
    }

    {
        // add function name to global symbol table
        SymbolFrame *frame = &((SymbolFrame *)ctx->symbol_stack.data)[0];
        const IRSymbol symbol = {
            .name = func_name->identifier,
            .type = func.return_type,
            .storage_class = function->specifiers.storage_class
        };

        vector_push(&frame->symbols, &symbol);

        IRBasicBlock entry = {
            .id = 0
        };

        code = vector_init(&entry.instructions, sizeof(IRInstruction));

        if (code != ERROR_OK) {
            destroy_function(&func);
            return code;
        }

        code = vector_push(&func.blocks, &entry);

        if (code != ERROR_OK) {
            destroy_function(&func);
            return code;
        }
    }

    IRBasicBlock *entry_block = func.blocks.data;

    ctx->function = &func;
    ctx->block = entry_block;

    // this is a new scope so push a new symbol frame
    {
        SymbolFrame frame = {0};
        code = vector_init(&frame.symbols, sizeof(IRSymbol));
        if (code != ERROR_OK) return code; // TODO cleanup

        code = vector_push(&ctx->symbol_stack, &frame);
        if (code != ERROR_OK) return code; // TODO cleanup
    }

    // take care of parameters
    if (function->declarator.function.parameter_count != 0) {
        lower_function_parameters(ctx, function, &func);
    }

    code = lower_compound_statement(ctx, function->body);

    if (code != ERROR_OK) {
        destroy_function(&func);
        return code;
    }

    if (!ctx->block->terminated) {
        /*
         * TODO:
         * - Implicit return for void functions.
         * - Special handling for reaching the end of main.
         * - Non-void fallthrough behaviour.
         */
        IRInstruction inst = {
            .kind = IR_INSTRUCTION_RETURN,
            // .source_span = ,
        };

        vector_push(&ctx->block->instructions, &inst);
        ctx->block->terminated = true;
    }

    func.last_id = ctx->next_temp;
    return vector_push(&module->IRFunctions, &func);
}

static Error lower_init_expression(LoweringContext *ctx, Expr *expression, IRValue *address) {
    switch (expression->kind) {
        case EXPR_CONSTANT: {
            if (expression->constant.kind != CONSTANT_INTEGER) {
                return ERROR_NOT_IMPLEMENTED;
            }

            *address = (IRValue){
                .kind = IR_VALUE_INTEGER_CONSTANT,
                .type = ctype_builtin(intsuf_to_ctype(expression->constant.integer.suffix)),
                .data.integer_constant = expression->constant.integer.unsigned_int,
            };
        } return ERROR_OK;
        case EXPR_IDENTIFIER: {
            IRSymbol *symbol;
            getSymbol(ctx, expression->identifier.name.data.string_or_character.str, &symbol);

            IRInstruction instruction = {
                .kind = IR_INSTRUCTION_LOAD
            };
            instruction.data.load_instruction.address = symbol->value;
            instruction.data.load_instruction.result.kind = IR_VALUE_TEMPORARY;
            instruction.data.load_instruction.result.type = symbol->type; //! TODO fix the fact that ts using pointer to base type
            instruction.data.load_instruction.result.data.temporary = get_temp(ctx);

            vector_push(&ctx->block->instructions, &instruction);

            *address = instruction.data.load_instruction.result;
        } return ERROR_OK;
        case EXPR_BINARY: {
            IRValue lhs;
            IRValue rhs;
            IRValue result = {0};

            lower_init_expression(ctx, expression->binary.left, &lhs);
            lower_init_expression(ctx, expression->binary.right, &rhs);

            if (lhs.kind != IR_VALUE_TEMPORARY && rhs.kind != IR_VALUE_TEMPORARY) {
                // fold constant
                result.kind = IR_VALUE_INTEGER_CONSTANT;
                result.data.integer_constant = lhs.data.integer_constant + rhs.data.integer_constant;
                result.type = lhs.type;
                *address = result;
                return ERROR_OK;
            }

            result.kind = IR_VALUE_TEMPORARY;
            result.type = lhs.type;
            result.data.temporary = get_temp(ctx);

            IRInstruction instruction = {
                .kind = bin_op_to_instruction[expression->binary.op],
                // .source_span = ,
                .data.binary_instruction = {
                    .lhs = lhs,
                    .rhs = rhs,
                    .result = result
                }
            };

            vector_push(&ctx->block->instructions, &instruction);

            *address = result;
        } return ERROR_OK;
        case EXPR_UNARY: {
            IRInstruction instruction = {0};
            instruction.kind = op_to_instruction[expression->unary.op];

            lower_expression(ctx, expression->unary.operand, &instruction.data.binary_instruction.lhs);

            instruction.data.binary_instruction.result = (IRValue){
                .kind = IR_VALUE_TEMPORARY,
                .type = instruction.data.binary_instruction.lhs.type,
                .data.temporary = get_temp(ctx)
            };

            vector_push(&ctx->block->instructions, &instruction);

            *address = instruction.data.binary_instruction.result;
        } return ERROR_OK;
        case EXPR_CALL: {
            IRSymbol *func_sym;
            Error code = getSymbol(ctx, expression->function_call.name->identifier.name.data.string_or_character.str, &func_sym);
            if (code != ERROR_OK) return code;

            IRValue *args = malloc(expression->function_call.argument_count * sizeof(IRValue));
            if (!args) return ERROR_ALLOCATION_FAILED;

            for (u64 i = 0; i < expression->function_call.argument_count; i++) {
                code = lower_expression(ctx, expression->function_call.args[i], &args[i]);
                if (code != ERROR_OK) return code;
            }

            bool has_result = func_sym->type->kind == CTYPE_VOID ? false : true;

            IRValue callee = {
                .kind = IR_VALUE_LABEL,
                .type = func_sym->type,
                .data.label = func_sym->name.data.string_or_character.str
            };

            IRValue func_res = {
                .kind = IR_VALUE_TEMPORARY,
                .type = func_sym->type,
                .data.temporary = has_result ? get_temp(ctx) : 0
            };

            IRInstruction instruction = {
                .kind = IR_INSTRUCTION_CALL,
                // .source_span = ,
                .data.call_instruction = {
                    .callee = callee,
                    .arguments = args,
                    .argument_count = expression->function_call.argument_count,
                    .result = has_result ? func_res : (IRValue){0},
                    .has_result = has_result
                }
            };

            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;

            *address = func_res; //! sum fancy pointer shit idk
        } return ERROR_OK;
        case EXPR_SUBSCRIPT:
        case EXPR_MEMBER:
        case EXPR_ASSIGN:
        case EXPR_CONDITIONAL:
        case EXPR_CAST:
            return ERROR_NOT_IMPLEMENTED;
        default:
            break;
    }

    return ERROR_OK;
}

static Error lower_initializer(LoweringContext *ctx, Initializer *initializer, IRValue *address) {
    if (initializer->kind == INITIALIZER_EXPRESSION) {
        IRValue value;
        lower_init_expression(ctx, initializer->expression, &value);

        IRInstruction instruction = {
            .kind = IR_INSTRUCTION_STORE,
            // .source_span = ,
        };
        instruction.data.store_instruction.address = *address;
        instruction.data.store_instruction.value = value;

        vector_push(&ctx->block->instructions, &instruction);
    } else if (initializer->kind == INITIALIZER_LIST) {
        return ERROR_NOT_IMPLEMENTED;
    } else {
        return ERROR_NOT_FOUND;
    }

    return ERROR_OK;
}

static Error lower_declaration(LoweringContext *ctx, const Declaration *declaration) {
    const CType *type = specifier_to_ctype(&declaration->specifiers);
    Error code;

    for (size_t i = 0; i < declaration->declarator_count; i++) {
        InitDeclarator *init_declarator = &declaration->declarators[i];
        Declarator *name;
        code = get_var_name(init_declarator->declarator, &name);
        if (code != ERROR_OK) return code;

        IRSymbol symbol = {
            .name = name->identifier,
            .type = type,
            .storage_class = declaration->specifiers.storage_class
        };

        IRInstruction instruction = {
            .kind = IR_INSTRUCTION_ALLOCATE,
        };
        instruction.data.allocate_instruction.type = symbol.type;
        instruction.data.allocate_instruction.address.kind = IR_VALUE_TEMPORARY;
        instruction.data.allocate_instruction.address.type = symbol.type;
        instruction.data.allocate_instruction.address.data.temporary = get_temp(ctx);
        symbol.value = instruction.data.allocate_instruction.address;

        if (!ctx->block) { // global scope
            code = vector_push(&ctx->module->IRDeclarations, &instruction);
            if (code != ERROR_OK) return code;
        } else {
            code = vector_push(&ctx->block->instructions, &instruction);
            if (code != ERROR_OK) return code;
        }

        if (init_declarator->initializer) {
            IRValue address = symbol.value;
            code = lower_initializer(ctx, init_declarator->initializer, &address);
            if (code != ERROR_OK) return code;
        }

        SymbolFrame *frame = &((SymbolFrame *)ctx->symbol_stack.data)[ctx->symbol_stack.length - 1];
        code = vector_push(&frame->symbols, &symbol);
        if (code != ERROR_OK) return code;
    }

    return ERROR_OK;
}

Error lower_ast(const TranslationUnit *unit, IRModule *module) {
    Error error = ERROR_OK;
    error = vector_init(&module->IRDeclarations, sizeof(IRDeclaration));
    if (error != ERROR_OK) return error;

    error = vector_init(&module->IRFunctions, sizeof(IRFunction));
    if (error != ERROR_OK) {
        vector_destroy(&module->IRFunctions);
        return error;
    }

    // init context
    LoweringContext ctx = {
        .module = module,
        .function = nullptr,
        .block = nullptr,
        .next_temp = 0
    };

    error = vector_init(&ctx.symbol_stack, sizeof(SymbolFrame));
    if (error != ERROR_OK) {
        destroy_module(module);
        return error;
    }

    {
        // push global symbol frame
        SymbolFrame frame = {};
        error = vector_init(&frame.symbols, sizeof(IRSymbol));
        if (error != ERROR_OK) {
            destroy_module(module);
            vector_destroy(&ctx.symbol_stack);
        }

        error = vector_push(&ctx.symbol_stack, &frame);
        if (error != ERROR_OK) {
            destroy_module(module);
            vector_destroy(&ctx.symbol_stack);
        }
    }

    for (size_t i = 0; i < unit->length; i++) {
        ExternalDeclaration *item = &((ExternalDeclaration *)unit->data)[i];

        if (item->kind == EXTERNAL_DECLARATION_FUNCTION_DEFINITION) {
            error = lower_function_definition(&ctx, &item->data.function_definition, module);

            ctx.block = nullptr;
            ctx.function = nullptr;
            ctx.next_temp = 0;
        } else if (item->kind == EXTERNAL_DECLARATION_DECLARATION) {
            error = lower_declaration(&ctx, &item->data.declaration);
            if (error != ERROR_OK) return error;
        }

        if (error != ERROR_OK) {
            destroy_module(module);
            return error;
        }
    }

    return ERROR_OK;
}