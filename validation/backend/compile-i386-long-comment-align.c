/*
 * Tentative scalar declarations must merge alignment across same-TU
 * redeclarations, emit rounded-up byte sizes for sub-byte scalars such as
 * _Bool, and compile cleanly with >100-char source comments and long symbols:
 * 01234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789
 */
int g_al_before;
_Alignas(64) int g_al_before;

_Alignas(64) int g_al_after;
int g_al_after;

static int s_al_before;
_Alignas(64) static int s_al_before;

_Alignas(64) static int s_al_after;
static int s_al_after;

_Bool g_tb;
static _Bool s_tb;
_Bool g_ib = 1;

int long_scalar_ident_0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef;

int keep_s(void)
{
	return s_al_before + s_al_after + s_tb +
	       long_scalar_ident_0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef;
}

/*
 * check-name: compile-i386-long-comment-align
 * check-command: compile -m32 -std=c11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: \\.comm[[:space:]]*g_al_before,4,64$
 * check-output-contains: \\.comm[[:space:]]*g_al_after,4,64$
 * check-output-contains: \\.local[[:space:]]*s_al_before$
 * check-output-contains: \\.comm[[:space:]]*s_al_before,4,64$
 * check-output-contains: \\.local[[:space:]]*s_al_after$
 * check-output-contains: \\.comm[[:space:]]*s_al_after,4,64$
 * check-output-contains: \\.comm[[:space:]]*g_tb,1,1$
 * check-output-contains: \\.local[[:space:]]*s_tb$
 * check-output-contains: \\.comm[[:space:]]*s_tb,1,1$
 * check-output-contains: ^g_ib:
 * check-output-contains: \\.size[[:space:]]*g_ib, 1$
 * check-output-contains: \\.comm[[:space:]]*long_scalar_ident_
 * check-output-excludes: \\.comm[[:space:]]*[gs]_tb,0
 * check-output-excludes: \\.size[[:space:]]*g_ib, 0
 */
