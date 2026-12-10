/*
 * Verify compile-i386 emits 32-bit symbol and .rodata string relocations for
 * global and local-static array initializers (including offsets, function
 * pointers, cast-wrapped addresses, EXPR_POS ranges, mixed int+pointer arrays,
 * and NULL elements) while preserving char/wchar_t string array initializers.
 */
typedef __WCHAR_TYPE__ wchar_t;

int gx = 10;
int gy = 20;
int garr[4] = { 1, 2, 3, 4 };

int fn1(int x) { return x + 1; }
int fn2(int x) { return x + 2; }

int *g_ptrs[] = { &gx, &gy, &garr[2], &gx + 1, &garr[0] - 1, (int *)0, nullptr };
int (*g_fns[])(int) = { fn1, &fn2, nullptr };
const char *g_strs[] = { "foo", "bar", "hello" + 2, (const char *)"baz", nullptr };
const wchar_t *g_wstrs[] = { L"AB" };
void *g_voids[] = { (void *)&gx, (void *)"vstr", (void *)0, nullptr };
int *g_rng[4] = { [0 ... 2] = &gx, [3] = &gy };
const char *g_srng[3] = { [0 ... 1] = "hi", [2] = "bye" };
const char *g_srng_ov[2] = { [0 ... 1] = "dead", [0 ... 1] = "live" };
unsigned long g_mix[] = { (unsigned long)&gx, 0x1234, 0, (unsigned long)"ok" };

char g_cs[] = "hello";
wchar_t g_ws[] = L"hi";

extern int g_fwd;
int *g_pfwd[2] = { &g_fwd, nullptr };
int g_fwd = 777;
void *g_self[2] = { g_self, &g_self[1] };

int use_local_static_arrays(int i)
{
	static int *ls_ptrs[] = { &gx, &garr[2], nullptr };
	static const char *ls_strs[] = { "lfoo", "lhello" + 2 };
	static unsigned long ls_mix[] = { (unsigned long)&gy, 0x5678, (unsigned long)"lok" };
	static char ls_cs[] = "local";

	return *ls_ptrs[0] + ls_strs[0][i] + (int)ls_mix[1] + ls_cs[i];
}

/*
 * check-name: compile-i386-array-ptr-init
 * check-command: compile --arch=i386 -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-contains: ^g_ptrs:$
 * check-output-contains: \\.long[[:space:]]*garr+8$
 * check-output-contains: \\.long[[:space:]]*gx+4$
 * check-output-contains: \\.long[[:space:]]*garr-4$
 * check-output-contains: ^g_fns:$
 * check-output-pattern(1): \\.long[[:space:]]*fn1$
 * check-output-pattern(1): \\.long[[:space:]]*fn2$
 * check-output-contains: ^g_strs:$
 * check-output-contains: \\.string[[:space:]]*"foo"$
 * check-output-contains: \\.string[[:space:]]*"bar"$
 * check-output-contains: \\.string[[:space:]]*"hello"$
 * check-output-contains: \\.string[[:space:]]*"baz"$
 * check-output-contains: \\.long[[:space:]]*\\.L[0-9][0-9]*+2$
 * check-output-contains: ^g_wstrs:$
 * check-output-contains: \\.long[[:space:]]*65$
 * check-output-contains: \\.long[[:space:]]*66$
 * check-output-contains: ^g_voids:$
 * check-output-contains: \\.string[[:space:]]*"vstr"$
 * check-output-contains: ^g_rng:$
 * check-output-pattern(7): \\.long[[:space:]]*gx$
 * check-output-pattern(3): \\.long[[:space:]]*gy$
 * check-output-contains: ^g_srng:$
 * check-output-contains: \\.string[[:space:]]*"hi"$
 * check-output-contains: \\.string[[:space:]]*"bye"$
 * check-output-contains: ^g_srng_ov:$
 * check-output-contains: \\.string[[:space:]]*"live"$
 * check-output-excludes: "dead"
 * check-output-contains: ^g_mix:$
 * check-output-contains: \\.long[[:space:]]*4660$
 * check-output-contains: \\.string[[:space:]]*"ok"$
 * check-output-contains: ^g_cs:$
 * check-output-contains: ^g_ws:$
 * check-output-contains: \\.long[[:space:]]*104$
 * check-output-contains: \\.long[[:space:]]*105$
 * check-output-contains: ^g_pfwd:$
 * check-output-contains: \\.long[[:space:]]*g_fwd$
 * check-output-contains: ^g_self:$
 * check-output-contains: \\.long[[:space:]]*g_self$
 * check-output-contains: \\.long[[:space:]]*g_self+4$
 * check-output-contains: \\.string[[:space:]]*"lfoo"$
 * check-output-contains: \\.string[[:space:]]*"lhello"$
 * check-output-contains: \\.string[[:space:]]*"lok"$
 * check-output-contains: \\.string[[:space:]]*"local"$
 * check-output-contains: \\.long[[:space:]]*22136$
 * check-output-excludes: insert v
 */
