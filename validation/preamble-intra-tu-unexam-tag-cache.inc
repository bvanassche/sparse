#define __bitwise __attribute__((bitwise))

struct S;
typedef typeof(sizeof(struct S *) ? 0U : 0U) __bitwise bw_t;

bw_t get_bw(void);
