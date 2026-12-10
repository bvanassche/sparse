/*
 * Cloning SYM_ARRAY types in inline.c:copy_type() and
 * symbol.c:strip_array_qualifiers() must deep-copy vla_freezes without
 * aliasing the ptr_list (preventing UAF/double-free crashes), mark cloned
 * automatic entries inline_clone so TU1 freezes do not leak into TU2, and
 * preserve permanent freezes for uncloned static locals in VLA bounds.
 */
enum e_vla_uaf : unsigned char { EVU = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_vla_uaf) == 16 &&
	       sizeof(struct box_vla_uaf) == 32, "vla_clone_no_cross_tu_leak");

enum e_vla_stat : unsigned char { EVS = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_vla_stat) == 1 &&
	       sizeof(struct box_vla_stat) == 2, "vla_static_local_frozen");

int test_strip_array_qualifiers_uaf(int n)
{
	enum e_sq : unsigned char;
	struct box_sq { char pad; enum e_sq e; };
	typedef const int vla_t[((struct box_sq){ .pad = 1, .e = (enum e_sq)2 }).e + n];
	enum { P = _Alignof(vla_t) };
	vla_t a;
	typeof_unqual(vla_t) b;
	return (int)(sizeof(a) + sizeof(b)) + P;
}

/*
 * check-name: reexam-vla-inline-uaf
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./reexam-vla-inline-uaf.inc ./reexam-vla-inline-uaf-tu1.inc $file
 */
