/*
 * Preamble nodes and structs referencing a preamble enum (fixed or non-fixed)
 * must still be recorded in tu_preamble_nodes after TU1 defines that enum so
 * TU2 resets their size, alignment, and modifiers cleanly.
 */
enum E : unsigned char {
	E2 = 2,
};

enum E_nf {
	ENF2 = 1,
};

_Static_assert(sizeof(struct Box) == 1, "tu2 struct Box size");
_Static_assert(_Alignof(struct Box) == 1, "tu2 struct Box align");
_Static_assert(_Alignof(g_box) == 1, "tu2 g_box align");
_Static_assert(_Alignof(g_e) == 1, "tu2 g_e align");
_Static_assert(sizeof(g_nf) == sizeof(int), "tu2 g_nf size");

int tu2_read(void)
{
	return (int)g_e + (int)g_box.e;
}

/*
 * check-name: preamble-enum-def-tu-isolation
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-enum-def-tu-isolation.inc preamble-enum-def-tu-isolation-tu1.inc $file
 */
