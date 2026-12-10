/*
 * In multi-TU compile invocations, find_tu_global_def() must not resolve a
 * TU2 static global to an unrelated TU1 external global sharing the same name.
 */
static int g_mt;
static int *p_mt = &g_mt;

void set_p_mt(int *q)
{
	p_mt = q;
}

static struct tu2_s { int a; } g_mt2;
static struct tu2_s *p_mt2 = &g_mt2;

void set_p_mt2(struct tu2_s *q)
{
	p_mt2 = q;
}

/*
 * check-name: compile-i386-multi-tu-static
 * check-command: compile -m32 -Wno-decl ./backend/compile-i386-multi-tu-static-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^p_mt\\.2:
 * check-output-contains: \\.long[[:space:]]*g_mt\\.2$
 * check-output-contains: movl[[:space:]]*%eax, p_mt\\.2
 * check-output-contains: ^p_mt2\\.2:
 * check-output-contains: \\.long[[:space:]]*g_mt2\\.2$
 * check-output-contains: movl[[:space:]]*%eax, p_mt2\\.2
 * check-output-excludes: ^p_mt2:
 * check-output-excludes: \\.long[[:space:]]*g_mt2$
 */
