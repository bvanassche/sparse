/*
 * Non-VLA constant array bounds and unevaluated VLA bounds inside sizeof,
 * _Alignof, _Generic, __builtin_types_compatible_p, and __builtin_has_attribute
 * must not freeze aggregate layouts, while evaluated VLAs still freeze.
 */
enum e_sz : unsigned char { ESZ = 1 } __attribute__((aligned(16)));
enum e_al : unsigned char { EAL = 1 } __attribute__((aligned(16)));
enum e_tcp : unsigned char { ETCP = 1 } __attribute__((aligned(16)));
enum e_gen : unsigned char { EGEN = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box_sz) == 16 && sizeof(struct box_sz) == 32, "sz_arr");
_Static_assert(_Alignof(struct box_al) == 16 && sizeof(struct box_al) == 32, "al_arr");
_Static_assert(_Alignof(struct box_tcp) == 16 && sizeof(struct box_tcp) == 32, "tcp_arr");
_Static_assert(_Alignof(struct box_gen) == 16 && sizeof(struct box_gen) == 32, "gen_arr");

/* Unevaluated VLA bounds must not freeze layouts. */
enum e_avla : unsigned char;
struct box_avla { char pad; enum e_avla e; };
int test_alignof_vla(int n)
{
	enum { A = _Alignof(int[((struct box_avla){ .pad = 1, .e = (enum e_avla)2 }).pad + n]) };
	return A;
}
enum e_avla : unsigned char { EAVLA = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_avla) == 16 && sizeof(struct box_avla) == 32, "alignof_vla");

enum e_ptrvla : unsigned char;
struct box_ptrvla { char pad; enum e_ptrvla e; };
int test_sizeof_ptr_to_vla(int n, void *p)
{
	enum { S = sizeof((int (*)[((struct box_ptrvla){ .pad = 1, .e = (enum e_ptrvla)2 }).e + n])p) };
	return S;
}
enum e_ptrvla : unsigned char { EPTRVLA = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_ptrvla) == 16 && sizeof(struct box_ptrvla) == 32, "ptr_to_vla");

enum e_hattr : unsigned char;
struct box_hattr { char pad; enum e_hattr e; };
enum { H = __builtin_has_attribute(int[((constexpr struct box_hattr){ .pad = 1, .e = (enum e_hattr)2 }).pad], packed) };
enum e_hattr : unsigned char { EHATTR = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_hattr) == 16 && sizeof(struct box_hattr) == 32, "has_attr_arr");

enum e_aderef : unsigned char;
struct box_aderef { char pad; enum e_aderef e; };
int test_alignof_deref_vla(int n, void *p)
{
	enum { A = _Alignof(*(int (*)[((struct box_aderef){ .pad = 1, .e = (enum e_aderef)2 }).e + n])p) };
	return A;
}
enum e_aderef : unsigned char { EADEREF = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_aderef) == 16 && sizeof(struct box_aderef) == 32, "alignof_deref_vla");

enum e_ssvla : unsigned char;
struct box_ssvla { char pad; enum e_ssvla e; };
int test_sizeof_sizeof_vla(int n, void *p)
{
	enum { S = sizeof(sizeof(*(int (*)[((struct box_ssvla){ .pad = 1, .e = (enum e_ssvla)2 }).e + n])p)) };
	return S;
}
enum e_ssvla : unsigned char { ESSVLA = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_ssvla) == 16 && sizeof(struct box_ssvla) == 32, "sizeof_sizeof_vla");

/* Unevaluated subexpressions inside an evaluated VLA bound must not freeze. */
__SIZE_TYPE__ test_vla_nested_uneval(int n, void *p)
{
	enum e_vb : unsigned char;
	struct box_vb { char pad; enum e_vb e; };
	auto r1 = sizeof(*(int (*)[__builtin_constant_p(((struct box_vb){ .pad = 1, .e = (enum e_vb)2 }).e) + n])p);
	_Static_assert(sizeof(r1) > 0, "r1");
	enum e_vb : unsigned char { EVB = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_vb) == 16 && sizeof(struct box_vb) == 32, "vla_bcp_not_frozen");

	enum e_vs : unsigned char;
	struct box_vs { char pad; enum e_vs e; };
	auto r2 = sizeof(*(int (*)[sizeof((struct box_vs){ .pad = 1, .e = (enum e_vs)2 }) + n])p);
	_Static_assert(sizeof(r2) > 0, "r2");
	enum e_vs : unsigned char { EVS = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_vs) == 16 && sizeof(struct box_vs) == 32, "vla_nested_sz_not_frozen");

	return r1 + r2;
}

/* Positive control: evaluated VLA typedef bound still freezes layout. */
__SIZE_TYPE__ test_vla_td_freeze(int n)
{
	enum e_td : unsigned char;
	struct box_td { char pad; enum e_td e; };
	typedef __typeof__(int[((struct box_td){ .pad = 1, .e = (enum e_td)2 }).e + n]) vla_t;
	vla_t a;
	auto r = sizeof(a);
	_Static_assert(sizeof(r) > 0, "r_td");
	enum e_td : unsigned char { ETD = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_td) == 1 && sizeof(struct box_td) == 2, "vla_td_frozen");
	return r;
}

/*
 * check-name: reexam-init-freeze-uneval-array
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./reexam-init-freeze-uneval-array.inc ./reexam-init-freeze-uneval-array-tu1.inc $file
 */
