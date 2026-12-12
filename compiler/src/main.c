#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "target/target.h"
#include "backend/na16_codegen.h"
#include "ir/ir.h"
#include "lexer/lexer.h"
#include "parser/parser.h"
#include "parser/token_stream.h"
#include "preprocessor/preprocessor.h"
#include "semantic_analyser/analyser.h"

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

    if ((code = parse_translation_unit(&parser, &unit)) != ERROR_OK) return (int)code;

    // SemanticContext semantic_context = {
    //     .target = target_na16(),
    //     .current_function_return_type = nullptr
    // };
    //
    // analyse_translation_unit(&semantic_context, unit.data);

    IRModule module = {
        .function_capacity = unit.capacity,
        .function_count = unit.length
    };

    module.functions = malloc(sizeof(IRFunction) * module.function_capacity);

    lower_ast(&unit, &module);

    {
        FILE *f = fopen("test.ir", "w");

        // for (IRModule) {
        //
        // }

    }

    return 0;

    {
        FILE *output = fopen("a.asm", "w");
        na16_emit_module(output, &module, target_na16());
        fclose(output);
    }

    translation_unit_destroy(&unit);
    source_file_destroy(&file);

    return EXIT_SUCCESS;
}
