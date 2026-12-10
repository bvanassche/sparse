/*
 * Deferred duplicate checks in -include preambles or earlier translation units
 * must not permanently cache incomplete size, alignment, or signedness on
 * extern objects or function parameters whose struct, union, or enum tag is
 * completed in a later translation unit.
 */
struct s {
	int x;
	int y;
};
struct s_a64 {
	int x;
	int y;
} __attribute__((aligned(64)));
struct s_m {
	int a;
	long b;
};
union u {
	int x;
	long y;
};
enum e64 {
	E_BIG = 1ULL << 40,
};
enum e_pack {
	EP_0 = 0,
	EP_1 = 1,
} __attribute__((packed));
enum e_mode {
	EM_0 = 0,
	EM_1 = 1,
} __attribute__((mode(DI)));
enum e_u {
	EU_0 = 0,
	EU_1 = 1,
};

_Static_assert(sizeof(v) == sizeof(struct s), "struct sizeof");
_Static_assert(_Alignof(v) == _Alignof(struct s), "struct alignof");
_Static_assert(sizeof(tv) == sizeof(struct s), "typedef sizeof");
_Static_assert(sizeof(v2) == sizeof(struct s), "typeof sizeof");
_Static_assert(sizeof(sv) == sizeof(struct s), "static inline ref sizeof");
_Static_assert(sizeof(mv) == sizeof(struct s_m), "multi-TU sizeof");
_Static_assert(sizeof(va64) == sizeof(struct s_a64), "aligned64 sizeof");
_Static_assert(_Alignof(va64) == 64, "aligned64 alignof");
_Static_assert(sizeof(uv) == sizeof(union u), "union sizeof");
_Static_assert(_Alignof(uv) == _Alignof(union u), "union alignof");
_Static_assert(sizeof(ev64) == sizeof(enum e64), "enum64 sizeof");
_Static_assert(_Alignof(ev64) == _Alignof(enum e64), "enum64 alignof");
_Static_assert(sizeof(evp) == 1, "packed enum sizeof");
_Static_assert(_Alignof(evp) == 1, "packed enum alignof");
_Static_assert(_Alignof(enum e_pack) == 1, "packed enum tag alignof");
_Static_assert(_Alignof(evp_a2) == 2, "packed enum aligned2 alignof");
_Static_assert(sizeof(evp2) == 1 && _Alignof(evp2) == 1, "typeof packed enum");
_Static_assert(sizeof(evm) == 8 && _Alignof(evm) == 8, "mode DI enum");

void take_e64(enum e64 x);

void call_e64(void)
{
	take_e64(E_BIG);
}

int check_evu(void)
{
	return evu >= 0;
}

struct s use_copy(void)
{
	struct s w = v;
	return w;
}

void use_assign(struct s a)
{
	v = a;
}

unsigned long long read_ev64(void)
{
	return ev64;
}

/*
 * check-name: extern-redecl-include-incomplete
 * check-command: test-linearize -m64 -Wno-decl -include ./extern-redecl-include-incomplete.inc ./extern-redecl-include-incomplete-tu1.inc $file
 *
 * check-output-start
call_e64:
.L0:
	<entry-point>
	call        take_e64, $0x10000000000
	ret


check_evu:
.L2:
	<entry-point>
	ret.32      $1


use_copy:
.L4:
	<entry-point>
	load.64     %r4 <- 0[v]
	ret.64      %r4


use_assign:
.L6:
	<entry-point>
	store.64    %arg1 -> 0[v]
	ret


read_ev64:
.L8:
	<entry-point>
	load.64     %r8 <- 0[ev64]
	ret.64      %r8


 * check-output-end
 */
