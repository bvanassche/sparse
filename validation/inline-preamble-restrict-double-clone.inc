#define __bitwise __attribute__((bitwise))
struct sf;
typedef typeof(__builtin_has_attribute(struct sf, packed)) __bitwise bw_t;
