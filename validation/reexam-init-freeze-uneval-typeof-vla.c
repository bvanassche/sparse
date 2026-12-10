/*
 * Parse-time typeof(VLA) must examine the type in an unevaluated context so
 * unused preamble inlines and unevaluated contexts (_Alignof, sizeof(T*),
 * sizeof(sizeof(T)), _Generic, unchosen __builtin_choose_expr) do not freeze
 * aggregate layouts, while live sizeof(typeof(VLA)) still freezes them.
 */
enum e_tv : unsigned char { ETV = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_tv) == 16 &&
	       sizeof(struct box_tv) == 32, "typeof_vla_cross_tu");

int test_uneval_typeof_vlas(int n)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	enum {
		A = _Alignof(__typeof__(int[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n])),
		B = sizeof(__typeof__(int[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n]) *),
		C = sizeof(sizeof(__typeof__(int[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n]))),
		D = __builtin_choose_expr(0, (int)sizeof(__typeof__(int[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n])), 1),
		E = _Generic((__typeof__(int[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n]) *)0, default: 2),
		F = sizeof(__typeof__(int (*)[((struct box1){ .pad = 1, .e = (enum e1)2 }).e + n])),
	};
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 16 &&
		       sizeof(struct box1) == 32, "uneval_typeof_vlas");
	return A + B + C + D + E + F;
}

int test_live_sizeof_typeof_vla(int n)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	auto r = sizeof(__typeof__(int[((struct box2){ .pad = 1, .e = (enum e2)2 }).e + n]));
	_Static_assert(sizeof(r) > 0, "r2");
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 1 &&
		       sizeof(struct box2) == 2, "live_sizeof_typeof_vla_frozen");
	return (int)r;
}

/*
 * check-name: reexam-init-freeze-uneval-typeof-vla
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./reexam-init-freeze-uneval-typeof-vla.inc ./reexam-init-freeze-uneval-typeof-vla-tu1.inc $file
 */
