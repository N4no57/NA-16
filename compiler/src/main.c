#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lexer/lexer.h"
#include "parser/parser.h"
#include "parser/token_stream.h"
#include "preprocessor/preprocessor.h"
#include "semantic_analyser/analyser.h"
#include "ir/ir.h"
#include "ir/irPrinter.h"
#include "target/target.h"
#include "backend/na16_codegen.h"
#include "ir/irChecker.h"

int main(void) {
    Error code;
    SourceFile file = {0};

    if ((code = source_file_load(&file, "test.c")) != ERROR_OK) return (int)code;

    Lexer lexer;
    Preprocessor preprocessor;
    TokenStream stream;
    Parser parser;

    lexer_init(&lexer, &file);
    if ((code = preprocessor_init(&preprocessor, &lexer)) != ERROR_OK) return (int)code;
    if ((code = token_stream_init(&stream, &preprocessor)) != ERROR_OK) return (int)code;

    parser_init(&parser, &stream);

    TranslationUnit unit;

    vector_init(&unit, sizeof(ExternalDeclaration));

    code = parse_translation_unit(&parser, &unit);
    if (code != ERROR_OK) return (int)code;

    // SemanticContext semantic_context = {
    //     .target = target_na16(),
    //     .current_function_return_type = nullptr
    // };
    //
    // analyse_translation_unit(&semantic_context, unit.data);

    IRModule module;
    code = lower_ast(&unit, &module);
    if (code != ERROR_OK) return (int)code;

    ir_check(&module);

    {
        FILE *f = fopen("test.ir", "w");
        code = emit_ir(f, &module);
        if (code != ERROR_OK) return (int)code;
        fclose(f);
    }

    {
        // FILE *output = fopen("a.asm", "w");
        // na16_emit_module(output, &module, target_na16());
        // fclose(output);
    }

    translation_unit_destroy(&unit);
    source_file_destroy(&file);
    destroy_module(&module);

    return EXIT_SUCCESS;
}
