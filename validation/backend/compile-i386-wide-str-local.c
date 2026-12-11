/*
 * Wide string literals referenced inside functions (both directly and via
 * dereference) must emit aligned element-sized .rodata entries instead of
 * narrow .string directives, while narrow literals still emit .string.
 */
const int *ret_wstr(void)
{
	return (const int *)L"AB";
}

int local_wstr(int i)
{
	const int *p = (const int *)L"CD";

	return p[i];
}

int first_w(void)
{
	return *L"Z";
}

const char *ret_nstr(void)
{
	return "narrow";
}

/*
 * check-name: compile-i386-wide-str-local
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^ret_wstr:
 * check-output-contains: ^local_wstr:
 * check-output-contains: ^first_w:
 * check-output-contains: ^ret_nstr:
 * check-output-contains: \\.section[[:space:]]*\\.rodata
 * check-output-contains: \\.align 4
 * check-output-contains: \\.long[[:space:]]*65$
 * check-output-contains: \\.long[[:space:]]*66$
 * check-output-contains: \\.long[[:space:]]*67$
 * check-output-contains: \\.long[[:space:]]*68$
 * check-output-contains: \\.long[[:space:]]*90$
 * check-output-contains: \\.string[[:space:]]*"narrow"
 * check-output-excludes: \\.string[[:space:]]*"AB"
 * check-output-excludes: \\.string[[:space:]]*"CD"
 */
