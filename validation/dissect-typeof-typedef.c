/*
 * test-dissect --param=dissect-show-all-symbols must resolve SYM_TYPEOF and
 * SYM_TYPEOF_UNQUAL typedefs before reporting them in do_file() instead of
 * printing "unknown type 10"/"11", and must not mark SYM_STRUCT/SYM_UNION
 * tags with typeof_resolving across member traversal (which would turn valid
 * self-referential typeof((struct S *)0) members into bad type).
 */
static inline int h(void)
{
	return 0;
}

typedef typeof(&h) fn_t;
typedef typeof_unqual(&h) fn_u_t;

struct S {
	typeof((struct S *)0) next;
	int val;
};

int f(struct S *p)
{
	return p->next->val;
}

/*
 * check-name: dissect-typeof-typedef
 * check-command: test-dissect --param=dissect-show-all-symbols -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*t fn_t[[:space:]]*int ( \\* )( \\.\\.\\. )
 * check-output-contains: def[[:space:]]*t fn_u_t[[:space:]]*int ( \\* )( \\.\\.\\. )
 * check-output-contains: def[[:space:]]*m S\\.next[[:space:]]*struct S \\*
 * check-output-contains: [[:space:]]-r-[[:space:]]*m S\\.val[[:space:]]*int
 * check-output-excludes: unknown type
 * check-output-excludes: bad type
 */
