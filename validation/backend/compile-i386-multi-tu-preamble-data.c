/*
 * Each translation unit of a multi-TU compile invocation must emit its own
 * instance of the static preamble objects. The tentative definitions of the
 * external objects declared in the -include preamble of all translation
 * units must result in a single .comm directive.
 */
int pm_x;
static int pm_z[3];

int pm_get2(void)
{
	return pm_x + pm_y + pm_z[2];
}

/*
 * check-name: compile-i386-multi-tu-preamble-data
 * check-command: compile --arch=i386 -Wno-decl -include backend/compile-i386-multi-tu-preamble-data.inc ./backend/compile-i386-multi-tu-preamble-data-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): \\.comm[[:space:]]*pm_x,4,4
 * check-output-pattern(1): ^pm_y\\.1:$
 * check-output-pattern(1): ^pm_y\\.2:$
 * check-output-pattern(1): \\.comm[[:space:]]*pm_z\\.1,8,4
 * check-output-pattern(1): \\.comm[[:space:]]*pm_z\\.2,12,4
 * check-output-pattern(1): movl[[:space:]]*pm_y\\.1,
 * check-output-pattern(1): movl[[:space:]]*pm_y\\.2,
 */
