#ifndef NA_16_ANALYSER_H
#define NA_16_ANALYSER_H

#include "../target/target.h"
#include "../parser/ast.h"
#include "../type.h"

typedef struct Symbol {
    CToken name;

    CType *type;

    StorageClass storage_class;

    bool defined;
} Symbol;

typedef struct SymbolFrame {
    size_t frame_id;

    Vector symbols;
} SymbolFrame;

typedef struct SemanticContext {
    const TargetInfo *target;
    const CType *current_function_return_type;

    Vector symbolStack;
} SemanticContext;

Error analyse_translation_unit(SemanticContext *context, const TranslationUnit *unit);

#endif //NA_16_ANALYSER_H
