/*
 * dissect.c:report_implicit() must guard against cyclic struct/union
 * containment via an active-recursion chain so cyclic structs/unions
 * terminate without stack overflow while valid non-cyclic repeated
 * members still report every visit.
 */

/* Direct self-containment */
struct Self {
	struct Self x;
};
void f_self(struct Self *a, struct Self *b)
{
	*a = *b;
}

/* Initializer-triggered report_implicit() on cyclic struct */
struct Self g_self;
struct Self h_self = { g_self };

/* Self-containment via typeof(type-name) and typeof(expr) */
struct TSelf {
	typeof(struct TSelf) x;
};
void f_tself(struct TSelf *a, struct TSelf *b)
{
	*a = *b;
}

struct TExprSelf {
	typeof(*(struct TExprSelf *)0) x;
};
void f_texpr(struct TExprSelf *a, struct TExprSelf *b)
{
	*a = *b;
}

/* Mutual cyclic struct containment */
struct MB;
struct MA {
	struct MB b;
};
struct MB {
	struct MA a;
};
void f_mutual(struct MA *x, struct MA *y)
{
	*x = *y;
}

/* Mutual cyclic union containment */
union UB;
union UA {
	union UB b;
};
union UB {
	union UA a;
};
void f_union(union UA *x, union UA *y)
{
	*x = *y;
}

/* Valid non-cyclic repeated struct members must both be reported */
struct Inner {
	int k;
};
struct Outer {
	struct Inner a;
	struct Inner b;
};
void f_outer(struct Outer *x, struct Outer *y)
{
	*x = *y;
}

/*
 * check-name: dissect-struct-cycle
 * check-command: test-dissect -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: f_self[[:space:]]*-w-[[:space:]]*m Self\\.\\*[[:space:]]*struct Self
 * check-output-contains: h_self[[:space:]]*-w-[[:space:]]*m Self\\.\\*[[:space:]]*struct Self
 * check-output-contains: f_tself[[:space:]]*-w-[[:space:]]*m TSelf\\.\\*[[:space:]]*struct TSelf
 * check-output-contains: f_texpr[[:space:]]*-w-[[:space:]]*m TExprSelf\\.\\*[[:space:]]*struct TExprSelf
 * check-output-contains: f_mutual[[:space:]]*-w-[[:space:]]*m MA\\.\\*[[:space:]]*struct MA
 * check-output-contains: f_mutual[[:space:]]*-w-[[:space:]]*m MB\\.\\*[[:space:]]*struct MB
 * check-output-contains: f_union[[:space:]]*-w-[[:space:]]*m UA\\.\\*[[:space:]]*union UA
 * check-output-contains: f_union[[:space:]]*-w-[[:space:]]*m UB\\.\\*[[:space:]]*union UB
 * check-output-pattern(1): f_outer[[:space:]]*-w-[[:space:]]*m Outer\\.\\*[[:space:]]*struct Outer
 * check-output-pattern(2): f_outer[[:space:]]*-w-[[:space:]]*m Inner\\.\\*[[:space:]]*struct Inner
 * check-output-excludes: bad type
 * check-output-excludes: unknown type
 *
 * check-error-start
dissect-struct-cycle.c:10:21: error: field 'x' has incomplete type 'struct Self'
dissect-struct-cycle.c:23:30: error: field 'x' has incomplete type 'struct TSelf'
dissect-struct-cycle.c:31:40: error: field 'x' has incomplete type 'struct TExprSelf'
dissect-struct-cycle.c:44:19: error: field 'a' has incomplete type 'struct MA'
dissect-struct-cycle.c:57:18: error: field 'a' has incomplete type 'union UA'
 * check-error-end
 */
