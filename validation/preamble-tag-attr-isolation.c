struct S {
	int x;
};

union U {
	int i;
	long *p;
};

struct S_post {
	int x;
};

union U_post {
	int i;
	long *p;
};

void g(union U u);
void g_post(union U_post u);
void g_def_pre(union U_def_pre u);
void g_def_post(union U_def_post u);

void test_tu2(void)
{
	struct S s = { 1 };
	struct S_post sp = { 1 };
	struct S_def_pre sdp = { 1 };
	struct S_def_post sdpo = { 1 };
	(void)s;
	(void)sp;
	(void)sdp;
	(void)sdpo;
	g(42);
	g_post(42);
	g_def_pre(42);
	g_def_post(42);
}

/*
 * check-name: preamble-tag-attr-isolation
 * check-command: sparse -Wdesignated-init -Wno-decl -include preamble-tag-attr-isolation.inc preamble-tag-attr-isolation-tu1.inc $file
 *
 * check-error-start
preamble-tag-attr-isolation.c:34:11: warning: incorrect type in argument 1 (invalid types)
preamble-tag-attr-isolation.c:34:11:    expected union U u
preamble-tag-attr-isolation.c:34:11:    got int
preamble-tag-attr-isolation.c:35:16: warning: incorrect type in argument 1 (invalid types)
preamble-tag-attr-isolation.c:35:16:    expected union U_post u
preamble-tag-attr-isolation.c:35:16:    got int
preamble-tag-attr-isolation.c:36:19: warning: incorrect type in argument 1 (invalid types)
preamble-tag-attr-isolation.c:36:19:    expected union U_def_pre u
preamble-tag-attr-isolation.c:36:19:    got int
preamble-tag-attr-isolation.c:37:20: warning: incorrect type in argument 1 (invalid types)
preamble-tag-attr-isolation.c:37:20:    expected union U_def_post u
preamble-tag-attr-isolation.c:37:20:    got int
 * check-error-end
 */
