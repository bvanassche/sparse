typedef unsigned int __attribute__((aligned(8))) a8_u32_t;
typedef short __attribute__((aligned(4))) a4_s16_t;

struct s_bf_low {
	char c;
	a8_u32_t __attribute__((aligned(2))) bf : 3;
};

struct s_bf_high {
	char c;
	a8_u32_t __attribute__((aligned(16))) bf : 3;
};

struct s_bf_s16 {
	char c;
	a4_s16_t __attribute__((aligned(2))) bf : 3;
};

_Static_assert(sizeof(struct s_bf_low) == 16 && _Alignof(struct s_bf_low) == 8, "bf_low");
_Static_assert(sizeof(struct s_bf_high) == 32 && _Alignof(struct s_bf_high) == 16, "bf_high");
_Static_assert(sizeof(struct s_bf_s16) == 8 && _Alignof(struct s_bf_s16) == 4, "bf_s16");

/*
 * check-name: bitfield-aligned-typedef-override
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
