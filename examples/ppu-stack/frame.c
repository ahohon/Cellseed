/* The address of a real local array crosses a translation-unit boundary. */
extern unsigned long update_slot(unsigned long slots[4], unsigned long lane, unsigned long delta);
unsigned long frame(unsigned long x, unsigned long y, unsigned long lane) {
    unsigned long slots[4] = {x, y, x + y, x ^ y};
    unsigned long previous = update_slot(slots, lane, y + 1);
    return previous + slots[0] + slots[1] + slots[2] + slots[3];
}
