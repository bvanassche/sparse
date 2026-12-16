/*
 * TU0 fixed-type enum snapshots must not trigger spurious -Wenum-mismatch
 * warnings when mixed with the same enum completed in TU1, while genuine
 * mismatches against distinct enums must still warn.
 */
enum E : unsigned char { A = 1 };
enum Other : unsigned char { B = 2 };

void test_tu1(void)
{
	enum E x = A;
	enum Other y = B;

	f_tu0(x);
	x = g_e;
	(void)(x == g_e);
	f_tu0(y);
	y = g_e;
}

/*
 * check-name: preamble-tu0-enum-mismatch-c23
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-tu0-enum-mismatch-c23.inc preamble-tu0-enum-mismatch-c23-tu0.inc $file
 *
 * check-error-start
preamble-tu0-enum-mismatch-c23.c:17:15: warning: mixing different enum types:
preamble-tu0-enum-mismatch-c23.c:17:15:    unsigned char enum Other
preamble-tu0-enum-mismatch-c23.c:17:15:    unsigned char enum E
preamble-tu0-enum-mismatch-c23.c:18:13: warning: mixing different enum types:
preamble-tu0-enum-mismatch-c23.c:18:13:    unsigned char enum E
preamble-tu0-enum-mismatch-c23.c:18:13:    unsigned char enum Other
 * check-error-end
 */
