#ifndef MIGA80_COMPILER_VALUE_IR_H
#define MIGA80_COMPILER_VALUE_IR_H

#include <limits.h>
#include <stdint.h>

#include "compiler/ir/ir.h"

#define MIGA80_MAX_CFG_JOINS ((MIGA80_MAX_BASIC_BLOCKS - 1U) / 3U)
#define MIGA80_MAX_VALUE_INSTRUCTIONS \
    (MIGA80_MAX_PARAMETERS + MIGA80_MAX_AST_NODES + \
     3U * MIGA80_MAX_STATEMENTS + MIGA80_MAX_CFG_JOINS * MIGA80_MAX_LOCALS)
#define MIGA80_INVALID_VALUE UINT_MAX

enum miga80_value_opcode {
    MIGA80_VALUE_CONSTANT,
    MIGA80_VALUE_PARAMETER,
    MIGA80_VALUE_NEG,
    MIGA80_VALUE_ADD,
    MIGA80_VALUE_SUB,
    MIGA80_VALUE_MUL,
    MIGA80_VALUE_MUL_FIX,
    MIGA80_VALUE_DIV_FIX,
    MIGA80_VALUE_DIV,
    MIGA80_VALUE_DIV_U,
    MIGA80_VALUE_FIX_FROM_I32,
    MIGA80_VALUE_I32_FROM_FIX,
    MIGA80_VALUE_EQ,
    MIGA80_VALUE_NE,
    MIGA80_VALUE_LT_I32,
    MIGA80_VALUE_LE_I32,
    MIGA80_VALUE_GT_I32,
    MIGA80_VALUE_GE_I32,
    MIGA80_VALUE_LT_U32,
    MIGA80_VALUE_LE_U32,
    MIGA80_VALUE_GT_U32,
    MIGA80_VALUE_GE_U32,
    MIGA80_VALUE_NORMALIZE_INTEGER,
    MIGA80_VALUE_CALL_PSET,
    MIGA80_VALUE_CALL_LAYER,
    MIGA80_VALUE_CALL_LINE_START,
    MIGA80_VALUE_CALL_LINE_END,
    MIGA80_VALUE_CALL_TRI_MIDDLE, MIGA80_VALUE_CALL_TRI_END,
    MIGA80_VALUE_CALL_SIN, MIGA80_VALUE_CALL_COS, MIGA80_VALUE_CALL_TIME,
    MIGA80_VALUE_CALL_CLS, MIGA80_VALUE_CALL_FLIP,
    MIGA80_VALUE_CALL_MUSIC_PLAY, MIGA80_VALUE_CALL_MUSIC_STOP,
    MIGA80_VALUE_CALL_MUSIC_POSITION, MIGA80_VALUE_CALL_MUSIC_MUTE,
    MIGA80_VALUE_CALL_COLOR_RESPONSE,
    MIGA80_VALUE_CALL_PRINT_START, MIGA80_VALUE_CALL_PRINT_END,
    MIGA80_VALUE_CALL_VIEW3, MIGA80_VALUE_CALL_POS3, MIGA80_VALUE_CALL_ROT3,
    MIGA80_VALUE_CALL_LIGHT3, MIGA80_VALUE_CALL_DRAW3, MIGA80_VALUE_CALL_FLIP3,
    MIGA80_VALUE_CALL_SGET, MIGA80_VALUE_CALL_SSET,
    MIGA80_VALUE_CALL_PAL, MIGA80_VALUE_CALL_PALT,
    MIGA80_VALUE_CALL_SPR_FLAGS, MIGA80_VALUE_CALL_SPR_SIZE, MIGA80_VALUE_CALL_SPR,
    MIGA80_VALUE_PHI
};

/* Common mapping for the stack backends and the optimising lowerer. */
static inline enum miga80_value_opcode miga80_scene3_call(enum miga80_ir_opcode opcode)
{
    switch (opcode) {
    case MIGA80_IR_CALL_VIEW3: return MIGA80_VALUE_CALL_VIEW3;
    case MIGA80_IR_CALL_POS3: return MIGA80_VALUE_CALL_POS3;
    case MIGA80_IR_CALL_ROT3: return MIGA80_VALUE_CALL_ROT3;
    case MIGA80_IR_CALL_LIGHT3: return MIGA80_VALUE_CALL_LIGHT3;
    case MIGA80_IR_CALL_DRAW3: return MIGA80_VALUE_CALL_DRAW3;
    case MIGA80_IR_CALL_FLIP3: return MIGA80_VALUE_CALL_FLIP3;
    default: return MIGA80_VALUE_CONSTANT;
    }
}

static inline int miga80_value_is_call(enum miga80_value_opcode opcode)
{
    return opcode >= MIGA80_VALUE_CALL_PSET && opcode <= MIGA80_VALUE_CALL_SPR;
}

static inline unsigned int miga80_value_call_arguments(
    enum miga80_value_opcode opcode)
{
    switch (opcode) {
    case MIGA80_VALUE_CALL_SIN:
    case MIGA80_VALUE_CALL_COS:
    case MIGA80_VALUE_CALL_CLS:
    case MIGA80_VALUE_CALL_MUSIC_PLAY:
    case MIGA80_VALUE_CALL_MUSIC_MUTE:
    case MIGA80_VALUE_CALL_COLOR_RESPONSE:
    case MIGA80_VALUE_CALL_PRINT_END:
    case MIGA80_VALUE_CALL_LAYER: return 1U;
    case MIGA80_VALUE_CALL_DRAW3:
    case MIGA80_VALUE_CALL_SGET:
    case MIGA80_VALUE_CALL_PAL:
    case MIGA80_VALUE_CALL_PALT:
    case MIGA80_VALUE_CALL_SPR_FLAGS:
    case MIGA80_VALUE_CALL_SPR_SIZE:
    case MIGA80_VALUE_CALL_TRI_MIDDLE:
    case MIGA80_VALUE_CALL_TRI_END:
    case MIGA80_VALUE_CALL_LINE_END: return 2U;
    case MIGA80_VALUE_CALL_VIEW3:
    case MIGA80_VALUE_CALL_POS3:
    case MIGA80_VALUE_CALL_ROT3:
    case MIGA80_VALUE_CALL_LIGHT3:
    case MIGA80_VALUE_CALL_SSET:
    case MIGA80_VALUE_CALL_SPR:
    case MIGA80_VALUE_CALL_LINE_START:
    case MIGA80_VALUE_CALL_PRINT_START:
    case MIGA80_VALUE_CALL_PSET: return 3U;
    default: return 0U;
    }
}

static inline unsigned int miga80_value_call_offset(
    enum miga80_value_opcode opcode)
{
    switch (opcode) {
    case MIGA80_VALUE_CALL_VIEW3: return MIGA80_ABI_RUNTIME_VIEW3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_POS3: return MIGA80_ABI_RUNTIME_POS3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_ROT3: return MIGA80_ABI_RUNTIME_ROT3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_LIGHT3: return MIGA80_ABI_RUNTIME_LIGHT3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_DRAW3: return MIGA80_ABI_RUNTIME_DRAW3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_FLIP3: return MIGA80_ABI_RUNTIME_FLIP3_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SGET: return MIGA80_ABI_RUNTIME_SGET_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SSET: return MIGA80_ABI_RUNTIME_SSET_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_PAL: return MIGA80_ABI_RUNTIME_PAL_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_PALT: return MIGA80_ABI_RUNTIME_PALT_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SPR_FLAGS: return MIGA80_ABI_RUNTIME_SPR_FLAGS_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SPR_SIZE: return MIGA80_ABI_RUNTIME_SPR_SIZE_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SPR: return MIGA80_ABI_RUNTIME_SPR_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_MUSIC_PLAY: return MIGA80_ABI_RUNTIME_MUSIC_PLAY_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_MUSIC_STOP: return MIGA80_ABI_RUNTIME_MUSIC_STOP_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_MUSIC_POSITION: return MIGA80_ABI_RUNTIME_MUSIC_POSITION_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_MUSIC_MUTE: return MIGA80_ABI_RUNTIME_MUSIC_MUTE_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_COLOR_RESPONSE: return MIGA80_ABI_RUNTIME_COLOR_RESPONSE_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_PRINT_START: return MIGA80_ABI_RUNTIME_PRINT_START_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_PRINT_END: return MIGA80_ABI_RUNTIME_PRINT_END_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_TRI_MIDDLE: return MIGA80_ABI_RUNTIME_TRI_MIDDLE_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_TRI_END: return MIGA80_ABI_RUNTIME_TRI_END_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_SIN: return MIGA80_ABI_RUNTIME_SIN_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_COS: return MIGA80_ABI_RUNTIME_COS_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_TIME: return MIGA80_ABI_RUNTIME_TIME_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_CLS: return MIGA80_ABI_RUNTIME_CLS_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_FLIP: return MIGA80_ABI_RUNTIME_FLIP_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_LAYER: return MIGA80_ABI_RUNTIME_LAYER_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_LINE_START:
        return MIGA80_ABI_RUNTIME_LINE_START_HANDLER_OFFSET;
    case MIGA80_VALUE_CALL_LINE_END:
        return MIGA80_ABI_RUNTIME_LINE_END_HANDLER_OFFSET;
    default: return MIGA80_ABI_RUNTIME_PSET_HANDLER_OFFSET;
    }
}

struct miga80_value_instruction {
    enum miga80_type type;
    enum miga80_value_opcode opcode;
    unsigned int left;
    unsigned int right;
    unsigned int third;
    uint32_t immediate;
    unsigned int parameter_index;
    unsigned int left_block;
    unsigned int right_block;
    unsigned int line;
    unsigned int column;
    unsigned int use_count;
    uint16_t live;
    uint16_t nonnegative_limit; /* Proved 0 <= i32 < limit. Zero means unknown. */
};

enum miga80_value_terminator {
    MIGA80_VALUE_RETURN,
    MIGA80_VALUE_JUMP,
    MIGA80_VALUE_BRANCH
};

struct miga80_value_basic_block {
    unsigned int first_value;
    unsigned int value_count;
    unsigned int predecessors[MIGA80_MAX_BLOCK_SUCCESSORS];
    unsigned int predecessor_count;
    unsigned int successors[MIGA80_MAX_BLOCK_SUCCESSORS];
    unsigned int successor_count;
    unsigned int condition;
    enum miga80_value_terminator terminator;
    unsigned int line;
    unsigned int column;
};

struct miga80_value_function {
    char name[MIGA80_MAX_NAME + 1U];
    unsigned int parameter_count;
    enum miga80_type parameter_types[MIGA80_MAX_PARAMETERS];
    enum miga80_type result_type;
    struct miga80_value_instruction values[MIGA80_MAX_VALUE_INSTRUCTIONS];
    unsigned int value_count;
    struct miga80_value_basic_block blocks[MIGA80_MAX_BASIC_BLOCKS];
    unsigned int block_count;
    unsigned int entry_block;
    unsigned int block_order[MIGA80_MAX_BASIC_BLOCKS];
    unsigned int block_order_count;
    unsigned int result;
    struct miga80_constant_pool pool;
};

int miga80_build_value_ir(const struct miga80_ir_function *source,
                          struct miga80_value_function *result,
                          struct miga80_diagnostic *diagnostic);

#endif
