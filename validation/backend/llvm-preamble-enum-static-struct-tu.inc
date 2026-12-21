enum E;
struct S { enum E x; };
static struct S s_g;
static inline void *get_sg(void) { return &s_g; }
