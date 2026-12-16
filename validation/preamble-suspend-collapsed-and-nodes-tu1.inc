/* TU1: collapse bw_e and lay out struct Box under aligned+bitwise enum E,
 * then trigger suspended TU0 probes via check_tu0_box()/check_tu0_bw(). */
enum __attribute__((aligned(16), bitwise)) E : unsigned short;

_Static_assert(_Alignof(bw_e) == 16, "TU1 bw_e align 16");
_Static_assert(sizeof(struct Box) == 32, "TU1 Box size 32");
_Static_assert(__builtin_offsetof(struct Box, x) == 16, "TU1 Box.x offset 16");

int use_tu1(void)
{
	int r = check_tu0_box();
	(void)check_tu0_bw();
	return r;
}

_Static_assert(sizeof(struct Box) == 32, "TU1 Box size still 32");
_Static_assert(__builtin_offsetof(struct Box, x) == 16, "TU1 Box.x offset still 16");
