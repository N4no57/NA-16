#ifndef NA_16_IR_H
#define NA_16_IR_H

#include <stdint.h>

#include "../lexer/source.h"
#include "../parser/ast.h"
#include "../type.h"

typedef enum IRValueKind {
    IR_VALUE_NONE,

    // value
    IR_VALUE_INTEGER_CONSTANT,  // char, short, int... and so on
    IR_VALUE_FLOATING_POINT,
    IR_VALUE_POINTER,           // fanciful way of saying integer constant but special

    // label
    IR_VALUE_LABEL,

    // location
    IR_VALUE_TEMPORARY,
} IRValueKind;

typedef u64 IRValueID;

typedef struct IRValue {
    IRValueKind kind;
    const CType *type;

    union {
        u64 integer_constant;
        double float_constant;
        uintptr_t pointer;
        IRValueID temporary;
        char *label;
    } data;
} IRValue;

typedef enum IRInstructionKind {
    // Constants
    IR_INSTRUCTION_CONSTANT, // This is a special instruction
    // examples of when it would show up in the IR are in things like constants for function arguments
    // so instead of "call fib(10) -> %0"
    // it would be:
    // %0 = i32 10
    // call fib(%0) -> %1
    // or during optimization through constant folding
    // "add i32 %0, i32 10, i32 2" -> "%0 = i32 12"

    // Memory
    IR_INSTRUCTION_LOAD,
    IR_INSTRUCTION_STORE,
    IR_INSTRUCTION_ALLOCATE,
    IR_INSTRUCTION_ADDRESS,

    // Unary arithmetic
    IR_INSTRUCTION_NEGATE,
    IR_INSTRUCTION_BITWISE_NOT,
    IR_INSTRUCTION_LOGICAL_NOT,

    // Arithmetic
    IR_INSTRUCTION_ADD,
    IR_INSTRUCTION_SUBTRACT,
    IR_INSTRUCTION_MULTIPLY,
    IR_INSTRUCTION_DIVIDE,
    IR_INSTRUCTION_MODULO,

    // Bitwise
    IR_INSTRUCTION_BITWISE_AND,
    IR_INSTRUCTION_BITWISE_OR,
    IR_INSTRUCTION_BITWISE_XOR,
    IR_INSTRUCTION_SHIFT_LEFT,
    IR_INSTRUCTION_SHIFT_RIGHT,

    // Comparisons
    IR_INSTRUCTION_EQUAL,
    IR_INSTRUCTION_NOT_EQUAL,
    IR_INSTRUCTION_LESS_THAN,
    IR_INSTRUCTION_LESS_EQUAL,
    IR_INSTRUCTION_GREATER_THAN,
    IR_INSTRUCTION_GREATER_EQUAL,

    // Type conversions
    IR_INSTRUCTION_CAST,

    // Control flow
    IR_INSTRUCTION_JUMP,
    IR_INSTRUCTION_BRANCH,

    // Functions
    IR_INSTRUCTION_CALL,

    // Return
    IR_INSTRUCTION_RETURN,

    IR_INSTRUCTION_COUNT
} IRInstructionKind;

typedef struct IRDeclaration {
    char *const name;

    IRValue value;
} IRDeclaration;

typedef uint32_t IRBlockID;

typedef struct IRInstruction {
    IRInstructionKind kind;
    SourceSpan source_span;

    union {
        struct {
            IRValue value;
            IRValue result;
        } constant_instruction;

        struct {
            IRValue address;
            IRValue result;
        } load_instruction;

        struct {
            IRValue address;
            IRValue value;
        } store_instruction;

        struct {
            IRValue address;
            const CType *type;
        } allocate_instruction;

        struct {
            IRValue lhs;
            IRValue rhs;
            IRValue result;
        } binary_instruction;

        struct {
            IRValue operand;
            const CType *target_type;
            IRValue result;
        } cast_instruction;

        struct {
            IRBlockID target;
        } jump_instruction;

        struct {
            IRValue condition;
            IRBlockID true_target;
            IRBlockID false_target;
        } branch_instruction;

        struct {
            IRValue callee;
            IRValue *arguments;
            size_t argument_count;
            IRValue result;
            bool has_result;
        } call_instruction;

        struct {
            bool has_value;
            IRValue value;
        } return_instruction;
    } data;
} IRInstruction;

typedef struct IRBasicBlock {
    IRBlockID id;

    Vector instructions;

    bool terminated;
} IRBasicBlock;

typedef struct IRFunction {
    char *name;
    SourceSpan source_span;
    Vector parameters; // IRDeclarations

    const CType *return_type;

    Vector blocks;

    IRBlockID entry_block;
    IRValueID last_id;
} IRFunction;

typedef struct IRModule {
    Vector IRDeclarations;
    Vector IRFunctions;
} IRModule;

Error destroy_module(IRModule *module);

Error lower_ast(const TranslationUnit *unit, IRModule *module);

#endif //NA_16_IR_H
