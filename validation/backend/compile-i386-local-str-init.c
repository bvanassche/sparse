/*
 * Automatic character and wide-character arrays initialized by a string
 * literal (braced, unbraced or in an automatic compound literal) must be
 * stored in a writable stack slot with trailing elements zeroed, rather
 * than bound to a read-only .rodata string label. String literals used as
 * pointers must still be emitted in .rodata.
 */
typedef __WCHAR_TYPE__ wchar_t;

int f_braced(void)
{
	char d[8] = { "hi" };

	d[0] = 'H';
	return d[0] + d[7];
}

int f_unbraced(void)
{
	char a[8] = "ab";

	return a[1] + a[7];
}

int f_exact_empty(void)
{
	char e[2] = "xy";
	char z[4] = "";

	return e[0] + e[1] + z[3];
}

int f_compound_lit(void)
{
	char *p = (char[8]){ "pq" };

	p[0] = 'P';
	return p[0] + p[7];
}

int f_wchar(void)
{
	wchar_t w[4] = L"mn";

	w[0] = L'M';
	return w[0] + w[1] + w[3];
}

const char *f_ptr(void)
{
	const char *s = "ro_keep";

	return s;
}

/*
 * check-name: compile-i386-local-str-init
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \\.string[[:space:]]*"hi"
 * check-output-excludes: \\.string[[:space:]]*"ab"
 * check-output-excludes: \\.string[[:space:]]*"xy"
 * check-output-excludes: \\.string[[:space:]]*"pq"
 * check-output-excludes: \\.string[[:space:]]*"mn"
 * check-output-contains: \\.string[[:space:]]*"ro_keep"
 * check-output-pattern(1): movb[[:space:]]*\\$104, [(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$105, 1[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$97, [(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$98, 1[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$120, [(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$121, 1[(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$112, [(]%esp[)]
 * check-output-pattern(1): movb[[:space:]]*\\$113, 1[(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$109, [(]%esp[)]
 * check-output-pattern(1): movl[[:space:]]*\\$110, 4[(]%esp[)]
 * check-output-contains: movb[[:space:]]*\\$0, 7[(]%esp[)]
 * check-output-contains: movl[[:space:]]*\\$0, 12[(]%esp[)]
 */
