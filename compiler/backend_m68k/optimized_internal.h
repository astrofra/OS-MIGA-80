#ifndef MIGA80_COMPILER_BACKEND_M68K_OPTIMIZED_INTERNAL_H
#define MIGA80_COMPILER_BACKEND_M68K_OPTIMIZED_INTERNAL_H

#include <limits.h>

#include "compiler/value_ir/value_ir.h"

#define MIGA80_DATA_REGISTER_COUNT 8U
#define MIGA80_NO_REGISTER (-1)
#define MIGA80_NO_SPILL_SLOT UINT_MAX

struct allocation_plan {
    int registers[MIGA80_MAX_VALUE_INSTRUCTIONS];
    unsigned int spill_slots[MIGA80_MAX_VALUE_INSTRUCTIONS];
    int saved_registers[MIGA80_DATA_REGISTER_COUNT];
    unsigned int spill_slot_count;
    unsigned int phi_temporary_slot;
    int guarded;
};

struct miga80_division_shift {
    unsigned int bits;
    uint32_t bias;
    int left, negate;
};

unsigned int miga80_power_of_two_shift(uint32_t constant);
int miga80_plan_division_shift(const struct miga80_value_function *function,
    const struct miga80_value_instruction *value, struct miga80_division_shift *shift);

int miga80_prepare_m68k_o1_plan(
    const struct miga80_value_function *function,
    struct allocation_plan **result,
    struct miga80_diagnostic *diagnostic);
void miga80_release_m68k_o1_plan(struct allocation_plan *plan);
int miga80_m68k_o1_backward_edge(const struct miga80_value_function *function,
                                unsigned int predecessor,
                                unsigned int successor);

#endif
