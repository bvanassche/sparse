/*
 * Tentative array definitions in the -include preamble that are completed
 * or initialized by the translation unit must be emitted once, with the
 * size and the initializer from the translation unit.
 */
static int pd_s[4];
int pd_g[5];
static int pd_i[2] = { 1, 2 };
int pd_j[3] = { 5, 6, 7 };

int pd_f(void)
{
	return pd_s[3] + pd_g[4] + pd_i[1] + pd_j[2];
}

/*
 * check-name: compile-i386-preamble-data
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-preamble-data.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*pd_s,
 * check-output-pattern(1): \\.comm[[:space:]]*pd_s,16,4
 * check-output-pattern(1): \\.comm[[:space:]]*pd_g,
 * check-output-pattern(1): \\.comm[[:space:]]*pd_g,20,4
 * check-output-pattern(0): \\.comm[[:space:]]*pd_i,
 * check-output-pattern(0): \\.comm[[:space:]]*pd_j,
 * check-output-pattern(1): ^pd_i:$
 * check-output-pattern(1): ^pd_j:$
 */
