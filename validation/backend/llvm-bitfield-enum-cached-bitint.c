typedef enum E { E0 = 1 } e_t;
e_t use_e(e_t x) { return x; }

struct __attribute__((packed)) SP {
	e_t f:3;
};

int get_enum_bf(struct SP *p) { return p->f; }
void set_enum_bf(struct SP *p, int v) { p->f = v; }

typedef unsigned _BitInt(128) u128_t;
u128_t use_u128(u128_t x) { return x; }

struct __attribute__((packed)) SP128 {
	unsigned _BitInt(128) f:20;
};

struct __attribute__((packed)) SP128_70 {
	unsigned _BitInt(128) f:70;
};

u128_t get_bi_bf(struct SP128 *p) { return p->f; }
void set_bi_bf(struct SP128 *p, u128_t v) { p->f = v; }
u128_t get_bi70_bf(struct SP128_70 *p) { return p->f; }

/*
 * check-name: llvm-bitfield-enum-cached-bitint
 * check-command: sparse-llvm-dis -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: load i8,
 * check-output-contains: store i8
 * check-output-contains: load i24,
 * check-output-contains: store i24
 * check-output-contains: load i72,
 */
