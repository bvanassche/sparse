/*
 * TU0 objects and pointers whose structs contain undefined fixed-type
 * preamble enums (directly or via typeof(enum E)) must snapshot their TU0
 * layout without freezing the shared preamble struct tag when TU1 later adds
 * attributes to the enum, while unmodified enums preserve struct identity.
 */
enum __attribute__((aligned(16))) E : unsigned char;

_Static_assert(sizeof(struct S1) == 16, "TU1 struct S1 must be 16");
_Static_assert(sizeof(g_s1) == 1, "TU0 g_s1 must remain 1");
_Static_assert(sizeof(*gp1) == 1, "TU0 *gp1 must remain 1");

_Static_assert(sizeof(struct S1_ptr) == 16, "TU1 struct S1_ptr must be 16");
_Static_assert(sizeof(*gp1_only) == 1, "TU0 *gp1_only must remain 1");

_Static_assert(sizeof(struct S1_init) == 16, "TU1 struct S1_init must be 16");
_Static_assert(sizeof(g_s1_init) == 1, "TU0 g_s1_init must remain 1");

_Static_assert(sizeof(struct S2) == 16, "TU1 struct S2 must be 16");
_Static_assert(sizeof(g_s2) == 1, "TU0 g_s2 must remain 1");
_Static_assert(sizeof(*gp2) == 1, "TU0 *gp2 must remain 1");

_Static_assert(sizeof(struct S2_ptr) == 16, "TU1 struct S2_ptr must be 16");
_Static_assert(sizeof(*gp2_only) == 1, "TU0 *gp2_only must remain 1");

/* Evaluated aggregate initializer on direct-enum struct freezes layout across TUs. */
_Static_assert(sizeof(struct S2_init) == 1, "initialized struct S2_init frozen at 1");
_Static_assert(sizeof(g_s2_init) == 1, "TU0 g_s2_init must remain 1");

void test_ctrl_identity(struct S2_ctrl x, struct S2_ctrl_init y)
{
	g_s2_ctrl = x;
	g_s2_ctrl_init = y;
}

/*
 * check-name: preamble-tu0-struct-undef-enum-freeze
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include preamble-tu0-struct-undef-enum-freeze.inc $file
 */
