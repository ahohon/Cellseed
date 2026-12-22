unsigned long update_slot(unsigned long slots[4], unsigned long lane, unsigned long delta) {
    lane &= 3;
    unsigned long previous = slots[lane];
    slots[lane] = previous ^ delta;
    return previous;
}
