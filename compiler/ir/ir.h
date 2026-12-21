#ifndef MIGA80_COMPILER_IR_H
#define MIGA80_COMPILER_IR_H

#include <limits.h>
#include <stdint.h>

#include "compiler/frontend/frontend.h"

#define MIGA80_MAX_IR_INSTRUCTIONS \
    (MIGA80_MAX_AST_NODES + 3U * MIGA80_MAX_STATEMENTS)
#define MIGA80_MAX_IR_STACK MIGA80_MAX_AST_NODES
#define MIGA80_MAX_BASIC_BLOCKS 64U
#define MIGA80_MAX_BLOCK_SUCCESSORS 2U
#define MIGA80_INVALID_BLOCK UINT_MAX

enum miga80_ir_opcode {
    MIGA80_IR_PUSH_I32,
    MIGA80_IR_PUSH_FIX,
    MIGA80_IR_PUSH_BOOL,
    MIGA80_IR_PUSH_STRING,
    MIGA80_IR_PUSH_SYMBOL,
    MIGA80_IR_PUSH_PARAMETER_I32,
    MIGA80_IR_PUSH_PARAMETER_BOOL,
    MIGA80_IR_PUSH_LOCAL_I32,
    MIGA80_IR_PUSH_LOCAL_BOOL,
    MIGA80_IR_STORE_LOCAL_I32,
    MIGA80_IR_STORE_LOCAL_BOOL,
    MIGA80_IR_NEG_I32,
    MIGA80_IR_ADD_I32,
    MIGA80_IR_SUB_I32,
    MIGA80_IR_MUL_I32,
    MIGA80_IR_MUL_FIX,
    MIGA80_IR_DIV_FIX,
    MIGA80_IR_DIV_I32,
    MIGA80_IR_DIV_U32,
    MIGA80_IR_FIX_FROM_I32,
    MIGA80_IR_I32_FROM_FIX,
    MIGA80_IR_EQ_I32,
    MIGA80_IR_NE_I32,
    MIGA80_IR_EQ_BOOL,
    MIGA80_IR_NE_BOOL,
    MIGA80_IR_LT_I32,
    MIGA80_IR_LE_I32,
    MIGA80_IR_GT_I32,
    MIGA80_IR_GE_I32,
    MIGA80_IR_LT_U32,
    MIGA80_IR_LE_U32,
    MIGA80_IR_GT_U32,
    MIGA80_IR_GE_U32,
    MIGA80_IR_NORMALIZE_INTEGER,
    MIGA80_IR_CALL_PSET,
    MIGA80_IR_CALL_LAYER,
    MIGA80_IR_CALL_LINE,
    MIGA80_IR_CALL_TRI,
    MIGA80_IR_CALL_SIN, MIGA80_IR_CALL_COS, MIGA80_IR_CALL_TIME,
    MIGA80_IR_CALL_CLS, MIGA80_IR_CALL_FLIP,
    MIGA80_IR_CALL_COLOR_RESPONSE, MIGA80_IR_CALL_PRINT,
    MIGA80_IR_CALL_MUSIC_PLAY, MIGA80_IR_CALL_MUSIC_STOP,
    MIGA80_IR_CALL_MUSIC_POSITION, MIGA80_IR_CALL_MUSIC_MUTE,
    MIGA80_IR_CALL_SPR, MIGA80_IR_CALL_SSET, MIGA80_IR_CALL_SGET,
    MIGA80_IR_CALL_PAL, MIGA80_IR_CALL_PALT,
    MIGA80_IR_CALL_VIEW3, MIGA80_IR_CALL_POS3, MIGA80_IR_CALL_ROT3,
    MIGA80_IR_CALL_LIGHT3, MIGA80_IR_CALL_DRAW3, MIGA80_IR_CALL_FLIP3,
    MIGA80_IR_BRANCH_FALSE,
    MIGA80_IR_JUMP,
    MIGA80_IR_RETURN
};

struct miga80_ir_instruction {
    enum miga80_ir_opcode opcode;
    enum miga80_type type;
    uint32_t operand;
    unsigned int line;
    unsigned int column;
};

struct miga80_ir_basic_block {
    unsigned int first_instruction;
    unsigned int instruction_count;
    unsigned int successors[MIGA80_MAX_BLOCK_SUCCESSORS];
    unsigned int successor_count;
};

struct miga80_ir_function {
    char name[MIGA80_MAX_NAME + 1U];
    unsigned int parameter_count;
    enum miga80_type parameter_types[MIGA80_MAX_PARAMETERS];
    unsigned int local_count;
    enum miga80_type local_types[MIGA80_MAX_LOCALS];
    enum miga80_type result_type;
    struct miga80_ir_instruction instructions[MIGA80_MAX_IR_INSTRUCTIONS];
    unsigned int instruction_count;
    struct miga80_ir_basic_block blocks[MIGA80_MAX_BASIC_BLOCKS];
    uint64_t block_loop_membership[MIGA80_MAX_BASIC_BLOCKS];
    unsigned int block_count;
    unsigned int entry_block;
    struct miga80_constant_pool pool;
};

struct miga80_ir_runtime {
    void *context;
    int (*pset)(void *context, uint32_t x, uint32_t y, uint32_t color);
    int (*layer)(void *context, uint32_t layer);
    int (*line)(void *context, uint32_t x0, uint32_t y0, uint32_t x1,
                uint32_t y1, uint32_t color);
    int (*cls)(void *context, uint32_t color);
    int (*flip)(void *context);
    uint32_t (*time)(void *context);
    int (*tri)(void *context, uint32_t x0, uint32_t y0, uint32_t x1,
               uint32_t y1, uint32_t x2, uint32_t y2, uint32_t color);
    int (*music_play)(void *context, uint32_t resource);
    int (*music_stop)(void *context);
    uint32_t (*music_position)(void *context);
    int (*music_mute)(void *context, uint32_t mask);
    int (*color_response)(void *context, uint32_t response);
    int (*print)(void *context, uint32_t resource, uint32_t x, uint32_t y,
                 uint32_t color);
    uint32_t (*sget)(void *context, uint32_t x, uint32_t y);
    int (*sset)(void *context, uint32_t x, uint32_t y, uint32_t color);
    int (*pal)(void *context, uint32_t from, uint32_t to);
    int (*palt)(void *context, uint32_t color, uint32_t transparent);
    int (*spr)(void *context, uint32_t tile, uint32_t x, uint32_t y,
               uint32_t width, uint32_t height, uint32_t flip_x, uint32_t flip_y);
    int (*scene3)(void *context, enum miga80_ir_opcode op, const uint32_t *args);
};

int miga80_lower_function(const struct miga80_ast_function *ast,
                          struct miga80_ir_function *ir,
                          struct miga80_diagnostic *diagnostic);
int miga80_validate_ir(const struct miga80_ir_function *ir,
                       struct miga80_diagnostic *diagnostic);
int miga80_evaluate_ir(const struct miga80_ir_function *ir,
                       const uint32_t *arguments, unsigned int argument_count,
                       uint32_t *result,
                       struct miga80_diagnostic *diagnostic);
int miga80_evaluate_ir_with_runtime(
    const struct miga80_ir_function *ir, const uint32_t *arguments,
    unsigned int argument_count, uint32_t *result,
    const struct miga80_ir_runtime *runtime,
    struct miga80_diagnostic *diagnostic);

#endif
