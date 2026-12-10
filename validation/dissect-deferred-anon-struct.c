/*
 * Anonymous structs and unions encountered while dissect_resolving != 0
 * (e.g. inside SYM_ARRAY->array_size or SYM_TYPEOF resolution) must be
 * named via deanon() before their member examination is deferred, so
 * callers that format or report their type before members are flushed do
 * not print "struct <noident>" / "union <noident>".
 */

/* 1. Anonymous struct variable referenced inside an array dimension */
struct C;
void use_c(struct C *p)
{
	(void)p;
}
static const struct {
	int x;
} foo[] = { { 1 } };
struct C {
	int bar[sizeof(foo) / sizeof(foo[0])];
};

/* 2. Anonymous struct member inside a deferred struct flushed by typeof() */
struct A {
	struct {
		int y;
	} anon;
};
typeof(((struct A *)0)->anon) y_anon;

/* 3. Anonymous struct member flushed during __builtin_offsetof in array size */
struct Off {
	int a;
	struct {
		int arr[4];
	} nested;
};
int f_off(int n)
{
	int v[n + __builtin_offsetof(struct Off, a)];
	return (int)sizeof(v);
}

/* 4. Named anonymous struct nested inside an unnamed anonymous struct */
struct U {
	struct {
		struct {
			int z;
		} inner;
	};
};
typeof(((struct U *)0)->inner) u_inner;

/* 5. Anonymous union member inside a deferred struct flushed by typeof() */
struct W {
	union {
		int u;
		char c;
	} uval;
};
typeof(((struct W *)0)->uval) w_uval;

/*
 * check-name: dissect-deferred-anon-struct
 * check-command: test-dissect -std=gnu11 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-pattern(1): def[[:space:]]*s :foo[[:space:]]*$
 * check-output-contains: [[:space:]]---[[:space:]]*v foo[[:space:]]*struct :foo const \\[0\\]
 * check-output-contains: def[[:space:]]*m :foo\\.x[[:space:]]*int
 * check-output-pattern(1): def[[:space:]]*s A:anon[[:space:]]*$
 * check-output-contains: def[[:space:]]*m A\\.anon[[:space:]]*struct A:anon
 * check-output-contains: [[:space:]]---[[:space:]]*m A\\.anon[[:space:]]*struct A:anon
 * check-output-contains: def[[:space:]]*v y_anon[[:space:]]*struct A:anon
 * check-output-pattern(1): def[[:space:]]*s Off:nested[[:space:]]*$
 * check-output-contains: def[[:space:]]*m Off\\.nested[[:space:]]*struct Off:nested
 * check-output-pattern(1): def[[:space:]]*s U[[:space:]]*$
 * check-output-pattern(1): def[[:space:]]*s U:inner[[:space:]]*$
 * check-output-contains: def[[:space:]]*m U\\.inner[[:space:]]*struct U:inner
 * check-output-contains: def[[:space:]]*m U:inner\\.z[[:space:]]*int
 * check-output-pattern(1): def[[:space:]]*s W:uval[[:space:]]*$
 * check-output-contains: def[[:space:]]*m W\\.uval[[:space:]]*union W:uval
 * check-output-contains: def[[:space:]]*v w_uval[[:space:]]*union W:uval
 * check-output-excludes: <noident>
 * check-output-excludes: unknown type
 * check-output-excludes: bad type
 */
