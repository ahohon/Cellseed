/* An index into variable-stride records plus a field from packed attributes.
 * Callers pass shift in [0,63]. No libc, PS3 SDK or platform interfaces. */
unsigned long slot(unsigned long index, unsigned long stride, unsigned long attributes,
                   unsigned long blocked, unsigned long shift) {
    return index * stride + ((attributes & ~blocked) >> shift);
}
