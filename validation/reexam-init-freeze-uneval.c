/*
 * Unevaluated compound literals and GCC union casts inside typeof, sizeof,
 * _Alignof, _Generic control, and __builtin_has_attribute must not freeze
 * aggregate layouts (including single-TU -include and post-'}' attribute cases),
 * while persistent constexpr/auto/VLA/selected-_Generic initializers triggered
 * from within sizeof() still freeze layouts.
 */
enum e_to_ext : unsigned char { ETO_A = 1 } __attribute__((aligned(16)));
enum e_sz : unsigned char { ESZ_A = 1 } __attribute__((aligned(16)));
enum e_al : unsigned char { EAL_A = 1 } __attribute__((aligned(16)));
enum e_gen : unsigned char { EGEN_A = 1 } __attribute__((aligned(16)));
enum e_attr : unsigned char { EATTR_A = 1 } __attribute__((aligned(16)));
enum e_uc_to : unsigned char { EUCTO_A = 1 } __attribute__((aligned(16)));
enum e_ce : unsigned char { ECE_A = 1 } __attribute__((aligned(16)));
enum e_auto : unsigned char { EAUTO_A = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box_to_ext) == 16 && sizeof(struct box_to_ext) == 32, "to_ext");
_Static_assert(_Alignof(struct box_sz) == 16 && sizeof(struct box_sz) == 32, "sz");
_Static_assert(_Alignof(struct box_al) == 16 && sizeof(struct box_al) == 32, "al");
_Static_assert(_Alignof(struct box_gen) == 16 && sizeof(struct box_gen) == 32, "gen");
_Static_assert(_Alignof(struct box_attr) == 16 && sizeof(struct box_attr) == 32, "attr");
_Static_assert(_Alignof(struct box_uc_to) == 16 && sizeof(struct box_uc_to) == 32, "uc_to");
_Static_assert(_Alignof(struct box_ce) == 1 && sizeof(struct box_ce) == 2, "ce frozen");
_Static_assert(g_ce.e == (enum e_ce)2, "ce value preserved");
_Static_assert(_Alignof(struct box_auto) == 1 && sizeof(struct box_auto) == 2, "auto frozen");

/* Post-'}' aligned attribute after unevaluated sizeof(compound literal). */
enum e_pa : unsigned char;
struct box_pa { char pad; enum e_pa e; };
enum e_pa : unsigned char { EPA_A = 1 } __attribute__((aligned(
	sizeof((struct box_pa){ .pad = 1, .e = (enum e_pa)2 }) ? 16 : 16)));
_Static_assert(_Alignof(struct box_pa) == 16 && sizeof(struct box_pa) == 32, "post_attr");

/* Positive control: _Generic selected branch still freezes layout. */
int test_gsel(void)
{
	enum e_gsel : unsigned char;
	struct box_gsel { char pad; enum e_gsel e; };
	auto x = _Generic(0, int: ((struct box_gsel){ .pad = 1, .e = (enum e_gsel)2 }).pad);
	_Static_assert(sizeof(x) == 1, "gsel x");
	enum e_gsel : unsigned char { EGSEL_A = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_gsel) == 1 && sizeof(struct box_gsel) == 2, "gsel frozen");
	return x;
}

/* Positive control: auto variable initialized from compound literal freezes layout. */
int test_auto_cl(void)
{
	enum e_acl : unsigned char;
	struct box_acl { char pad; enum e_acl e; };
	auto x = ((struct box_acl){ .pad = 1, .e = (enum e_acl)2 }).e;
	_Static_assert(sizeof(x) == 1, "acl x");
	enum e_acl : unsigned char { EACL_A = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_acl) == 1 && sizeof(struct box_acl) == 2, "acl frozen");
	return x;
}

/* Positive control: VLA bound inside sizeof() still freezes layout. */
__SIZE_TYPE__ test_vla_sizeof(int n, void *p)
{
	enum e_vla : unsigned char;
	struct box_vla { char pad; enum e_vla e; };
	auto sz = sizeof(*(int (*)[((struct box_vla){ .pad = 1, .e = (enum e_vla)2 }).e + n])p);
	_Static_assert(sizeof(sz) == sizeof(sizeof(int)), "vla sz");
	enum e_vla : unsigned char { EVLA_A = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_vla) == 1 && sizeof(struct box_vla) == 2, "vla frozen");
	return sz;
}

/* Runtime pointer-to-VLA declaration and sizeof(VLA) freeze the layout. */
static void tu2_vla(void)
{
	auto x = ({ vla_pv_t *p = (void *)0; p != (void *)0; });
	auto y = sizeof(vla_sv_t);
	_Static_assert(sizeof(x) == sizeof(int), "pv x");
	_Static_assert(sizeof(y) == sizeof(sizeof(int)), "sv y");
	(void)x;
	(void)y;
}

enum e_pv : unsigned char { EPV_A = 1 } __attribute__((aligned(16)));
enum e_sv : unsigned char { ESV_A = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_pv) == 1 && sizeof(struct box_pv) == 2, "pv frozen");
_Static_assert(_Alignof(struct box_sv) == 1 && sizeof(struct box_sv) == 2, "sv frozen");

/*
 * check-name: reexam-init-freeze-uneval
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./reexam-init-freeze-uneval.inc ./reexam-init-freeze-uneval-tu1.inc $file
 */
