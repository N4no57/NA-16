#include "analyser.h"

Error analyse_statement(SemanticContext *context, const Statement *statement) {
    if (statement->kind == STATEMENT_COMPOUND) {
        SymbolFrame frame = {
            .frame_id = context->symbolStack.length
        };
        const Error code = vector_init(&frame.symbols, sizeof(Symbol));
        if (code != ERROR_OK) return code;

        
    } else if (statement->kind == STATEMENT_JUMP) {
        const JumpStatement *jump_statement = &statement->data.jump_statement;

        if (jump_statement->kind == JUMP_STATEMENT_RETURN) {

        }
    }

    return ERROR_OK;
}

Error analyse_function_definition(SemanticContext *context, const FunctionDefinition *function) {
    // TODO figure out current function return type

    return analyse_statement(context, function->body);
}

Error analyse_declaration(SemanticContext *context, const Declaration *declaration) {
    // CType *type; // TODO get type from declaration

    // for each declarator generate symbol
    for (size_t i = 0; i < declaration->declarator_count; i++) {
        // TODO
        // InitDeclarator *init_dec = &declaration->declarators[i];
        // Declarator *decl = init_dec->declarator;

        // decl->
    }

    // for each initializer check if valid

    return ERROR_OK;
}

Error analyse_translation_unit(SemanticContext *context, const TranslationUnit *unit) {
    for (size_t i = 0; i < unit->length; i++) {
        const ExternalDeclaration *declaration = &((ExternalDeclaration *)unit->data)[i];
        if (declaration->kind == EXTERNAL_DECLARATION_DECLARATION) {
            // const Error code = 0; // TODO
        } else {
            const Error code = analyse_function_definition(context, &declaration->data.function_definition);
            if (code != ERROR_OK) return code;
        }
    }

    return ERROR_OK;
}