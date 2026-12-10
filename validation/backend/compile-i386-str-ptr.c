/*
 * Global and local static pointers initialized from string literals (including
 * offsets, forward declarations, embedded NULs, wide strings, and pointer-to-
 * pointer references) must emit .rodata string storage and .data .long
 * relocations so runtime loads and updates operate on the static pointer.
 */
const char *g_str = "hello";
const char *g_off = "abcdef" + 2;
const char *g_nul = "a\0b";
const char **g_pstr = &g_str;
extern const char *g_fwd;
const char **g_pfwd = &g_fwd;
const char *g_fwd = "world";
const char *g_tent;
const char *g_tent = "tent";
const int *g_wstr = (const int *)L"AB";

char get_g_str(int i)
{
	return g_str[i];
}

void set_g_str(const char *p)
{
	g_str = p;
}

char get_g_off(void)
{
	return g_off[0];
}

char get_g_nul_b(void)
{
	return g_nul[2];
}

char get_g_pstr(void)
{
	return (*g_pstr)[1];
}

char get_g_fwd(void)
{
	return (*g_pfwd)[0];
}

char get_g_tent(void)
{
	return g_tent[0];
}

int get_g_wstr(int i)
{
	return g_wstr[i];
}

char get_local_static_str(int upd)
{
	static const char *ls = "local";
	if (upd)
		ls = "NEW";
	return ls[0];
}

/*
 * check-name: compile-i386-str-ptr
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^g_str:
 * check-output-contains: ^g_off:
 * check-output-contains: ^g_nul:
 * check-output-contains: ^g_pstr:
 * check-output-contains: \\.long[[:space:]]*g_str$
 * check-output-contains: ^g_pfwd:
 * check-output-contains: \\.long[[:space:]]*g_fwd$
 * check-output-contains: ^g_fwd:
 * check-output-contains: ^g_tent:
 * check-output-excludes: \\.comm[[:space:]]*g_tent,
 * check-output-contains: ^g_wstr:
 * check-output-contains: \\.string[[:space:]]*"hello"
 * check-output-contains: \\.string[[:space:]]*"abcdef"
 * check-output-contains: \\.string[[:space:]]*"a\\\\0b"
 * check-output-contains: \\.string[[:space:]]*"world"
 * check-output-contains: \\.string[[:space:]]*"tent"
 * check-output-contains: \\.string[[:space:]]*"local"
 * check-output-contains: \\.long[[:space:]]*\\.L[0-9][0-9]*+2$
 * check-output-contains: \\.long[[:space:]]*65$
 * check-output-contains: \\.long[[:space:]]*66$
 */
