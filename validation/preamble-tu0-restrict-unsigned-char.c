/*
 * same_restrict_type() must equate 'int' and 'signed int' (ignoring
 * MOD_EXPLICITLY_SIGNED) while keeping 'char', 'signed char', and
 * 'unsigned char' distinct under -funsigned-char.
 */
struct sf {
	int a;
} __attribute__((packed));

_Static_assert(sizeof(bw_ctrl) == sizeof(long), "TU1 bw_ctrl is long");
_Static_assert(sizeof(g_ctrl) == sizeof(int), "TU0 g_ctrl is int");

void test_unsigned_char(void)
{
	bw_ctrl k = g_ctrl;
	bw_int a = g_int;
	bw_uch b = g_uch;
	bw_sch c = g_sch;

	(void)k;
	(void)a;
	(void)b;
	(void)c;
}

/*
 * check-name: preamble-tu0-restrict-unsigned-char
 * check-command: sparse -m64 -std=gnu23 -funsigned-char -Wbitwise -Wno-decl -include preamble-tu0-restrict-signed-char.inc $file
 *
 * check-error-start
preamble-tu0-restrict-unsigned-char.c:15:21: warning: incorrect type in initializer (different base types)
preamble-tu0-restrict-unsigned-char.c:15:21:    expected restricted bw_ctrl [usertype] k
preamble-tu0-restrict-unsigned-char.c:15:21:    got restricted bw_ctrl [addressable] [toplevel] [usertype] g_ctrl
preamble-tu0-restrict-unsigned-char.c:17:20: warning: incorrect type in initializer (different base types)
preamble-tu0-restrict-unsigned-char.c:17:20:    expected restricted bw_uch [usertype] b
preamble-tu0-restrict-unsigned-char.c:17:20:    got restricted bw_uch [addressable] [toplevel] [usertype] g_uch
preamble-tu0-restrict-unsigned-char.c:18:20: warning: incorrect type in initializer (different base types)
preamble-tu0-restrict-unsigned-char.c:18:20:    expected restricted bw_sch [usertype] c
preamble-tu0-restrict-unsigned-char.c:18:20:    got restricted bw_sch [addressable] [toplevel] [usertype] g_sch
 * check-error-end
 */
