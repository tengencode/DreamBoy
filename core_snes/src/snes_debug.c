#include "snes_internal.h"

const snes_cart_info_t *snes_debug_cart(const snes_t *s) {
    return &s->cart;
}
