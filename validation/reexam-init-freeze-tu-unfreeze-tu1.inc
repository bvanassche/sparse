static constexpr struct box g_ce = { .pad = 1, .e = (enum late_e)4 };
_Static_assert(g_ce.e == (enum late_e)4, "tu1 pre e");

enum late_e : unsigned char { LATE_A = 1 } __attribute__((aligned(16)));

/*
 * Examine enclosing struct and array in TU1 while struct box is frozen in TU1
 * and enum late_e is already complete.
 */
unsigned long tu1_probe(void)
{
	return (unsigned long)(sizeof(struct outer) + sizeof(g_arr) + g_ce.pad);
}
