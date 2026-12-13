#include "ir.h"

#include <stdlib.h>
#include <string.h>

Error ir_instruction_append(IRBasicBlock *block, const IRInstruction *instruction) {
    if (block->instruction_count >= block->instruction_capacity) {
        if (block->instruction_capacity == 0) block->instruction_capacity = 8;
        else block->instruction_capacity *= 2;
        IRInstruction *tmp = realloc(block->instructions, sizeof(IRInstruction) * block->instruction_capacity);
        if (tmp == nullptr) {
            return false;
        }
        block->instructions = tmp;
    }

    block->instructions[block->instruction_count++] = *instruction;
    return true;
}

Error ir_block_append(IRFunction *function, const IRBasicBlock *block) {
    if (function->block_count >= function->block_capacity) {
        if(function->block_capacity == 0) function->block_capacity = 8;
        else function->block_capacity *= 2;

        IRBasicBlock *tmp = realloc(function->blocks, sizeof(IRBasicBlock) * function->block_capacity);
        if (tmp == nullptr) {
            return false;
        }
        function->blocks = tmp;
    }

    function->blocks[function->block_count++] = *block;
    return true;
}

// bool ir_function_append(IRModule *module, const IRFunction *function) {
//     if (module->function_count >= module->function_capacity) {
//         module->function_capacity *= 2;
//         IRFunction *tmp = realloc(module->functions, sizeof(IRFunction) * module->function_capacity);
//         if (tmp == nullptr) {
//             return false;
//         }
//         module->functions = tmp;
//     }
//
//     module->functions[module->function_count++] = *function;
//     return true;
// }

static constexpr CTypeKind specifier_to_ctype_table[0x1FF] = { // TODO fix magic number
    [TYPE_SPEC_CHAR | TYPE_SPEC_UNSIGNED] = CTYPE_UNSIGNED_CHAR,
    [TYPE_SPEC_CHAR] = CTYPE_CHAR,
    [TYPE_SPEC_SHORT | TYPE_SPEC_UNSIGNED] = CTYPE_UNSIGNED_SHORT,
    [TYPE_SPEC_SHORT] = CTYPE_SHORT,
    [TYPE_SPEC_INT | TYPE_SPEC_UNSIGNED] = CTYPE_UNSIGNED_INT,
    [TYPE_SPEC_INT] = CTYPE_INT,
    [TYPE_SPEC_LONG | TYPE_SPEC_UNSIGNED] = CTYPE_UNSIGNED_LONG,
    [TYPE_SPEC_LONG] = CTYPE_LONG,
    [TYPE_SPEC_FLOAT] = CTYPE_FLOAT,
    [TYPE_SPEC_DOUBLE] = CTYPE_DOUBLE,
    [TYPE_SPEC_VOID] = CTYPE_VOID
};

CTypeKind specifier_to_ctype(DeclarationSpecifiers specifiers) {
    CTypeKind type =  specifier_to_ctype_table[specifiers.type_specifiers];

    if (type == CTYPE_LONG || type == CTYPE_UNSIGNED_LONG) {
        if (specifiers.long_count == 2) {
            type = type == CTYPE_LONG ? CTYPE_LONG_LONG : CTYPE_UNSIGNED_LONG_LONG;
        }
    }

    return type;
}

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
///
/// AST -> IR lowerer
///
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

// static Error lower_compound_statement(CompoundStatement *statement, IRBasicBlock *block);
//
// static Error lower_expression(Expr *expression, IRValue *result) {
//     switch (expression->kind) {
//         case EXPR_INTEGER:
//             *result = (IRValue){
//                 .kind = IR_VALUE_INTEGER_CONSTANT,
//                 .type = expression->type,
//                 .data.integer_constant = expression->data.integer_constant.value,
//             };
//             return true;
//         case EXPRESSION_COMMA:
//             // if (!lower_expression(expression->data.comma.left, )) return false;
//             // if (!lower_expression(expression->data.comma.right, )) return false;
//             break;
//     }
//
//     return false;
// }
//
// static Error lower_jump_statement(JumpStatement *statement, IRBasicBlock *block) {
//     IRInstruction instruction = {
//         .kind = IR_INSTRUCTION_RETURN,
//         .data.return_instruction = {
//             .has_value = statement->data.return_statement.expression != nullptr
//         }
//     };
//
//     switch (statement->kind) {
//         case JUMP_STATEMENT_RETURN:
//             if (statement->data.return_statement.expression != nullptr) {
//                 if (!lower_expression(statement->data.return_statement.expression, &instruction.data.return_instruction.value)) return false;
//             }
//             instruction.source_span = statement->data.return_statement.expression->span;
//             block->terminated = true;
//             return ir_instruction_append(block, &instruction);
//     }
//
//     return false;
// }
//
static Error lower_statement(Statement *statement, IRBasicBlock *block) {
    switch (statement->kind) {
        case STATEMENT_COMPOUND:
            if (!lower_compound_statement(statement, block)) return false;
            break;
        case STATEMENT_JUMP:
            if (!lower_jump_statement(&statement->data.jump_statement, block)) return false;
            break;
    }

    return true;
}

static Error lower_compound_statement(Statement *statement, IRBasicBlock *block) {
    Vector *stmts = &statement->data.compound_statement.items;

    for (size_t i = 0; i < stmts->length; i++) {
        BlockItem *item = &((BlockItem *)stmts->data)[i];

        switch (item->kind) {
            case BLOCK_ITEM_STATEMENT:
                if (!lower_statement(&item->data.statement, block)) return false;
                break;
            case BLOCK_ITEM_DECLARATION:
                /*
                 * TODO: lower declarations
                 */
                return false;
        }
    }

    return true;
}

static Error lower_function_definition(FunctionDefinition *function, IRModule *module) {
    Declarator *func_name = &function->declarator;
    while (1) {
        if (func_name->kind == DECL_IDENTIFIER) break;

        if (func_name->kind == DECL_FUNCTION) {
            func_name = func_name->function.inner;
            continue;
        }

        if (func_name->kind == DECL_ARRAY) {
            func_name = func_name->array.inner;
            continue;
        }

        if (func_name->kind == DECL_POINTER) {
            func_name = func_name->pointer.inner;
            continue;
        }

        if (func_name->kind == DECL_ABSTRACT) {
            return -1;
        }
    }

    IRFunction func = {
        .name = strdup(func_name->identifier.data.string_or_character.str),
        .source_span = function->body->span,
        .return_type = ctype_builtin(specifier_to_ctype(function->specifiers)),
        .blocks = nullptr
    };

    if (func.name == nullptr) {
        return false;
    }

    {
        const IRBasicBlock entry = {
            .id = 0
        };

        if (!ir_block_append(&func, &entry)) {
            // destroy ir function
            return false;
        }
    }

    IRBasicBlock *entry_block = &func.blocks[func.entry_block];

    if (!lower_compound_statement(function->body, entry_block)) {
        // destroy ir function
        return false;
    }

    if (!entry_block->terminated) {
        /*
         * TODO:
         * - Implicit return for void functions.
         * - Special handling for reaching the end of main.
         * - Non-void fallthrough behaviour.
         */
        // destroy ir function
        return false;
    }

    // return ir_function_append(module, &func);
}

static Error lower_declaration(Declaration *declaration, Vector *decl_list) {
    const CType *type = ctype_builtin(specifier_to_ctype(declaration->specifiers));

    for (size_t i = 0; i < declaration->declarator_count; i++) {
        InitDeclarator *init_declarator = &declaration->declarators[i];
        // init_declarator->declarator.
    }

    return ERROR_OK;
}

Error lower_ast(TranslationUnit *unit, IRModule *module) {
    vector_init(&module->IRDeclarations, sizeof(IRDeclaration));

    for (size_t i = 0; i < unit->length; i++) {
        ExternalDeclaration *item = &((ExternalDeclaration *)unit->data)[i];
        Error error;

        if (item->kind == EXTERNAL_DECLARATION_FUNCTION_DEFINITION) {
            error = lower_function_definition(&item->data.function_definition, module);
        } else if (item->kind == EXTERNAL_DECLARATION_DECLARATION) {
            error = lower_declaration(&item->data.declaration, &module->IRDeclarations);
        }

        if (error != ERROR_OK) return error;
    }

    return ERROR_OK;
}