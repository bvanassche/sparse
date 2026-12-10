/*
 * Verify EXPR_STATEMENT, null EXPR_SYMBOL, and hash visited lookup in
 * type_is_context_dependent().
 */
struct tag_stmt;
extern struct tag_stmt *p_stmt;

void define_stmt_tag(void)
{
	struct tag_stmt {
		typeof(({ 1; })) x;
	};
}

void use_other_tags(void)
{
	struct tag_s0 { int a; };
	struct tag_s1 { struct tag_s0 *a; struct tag_s0 *b; };
	struct tag_s2 { struct tag_s1 *a; struct tag_s1 *b; };
	struct tag_s3 { struct tag_s2 *a; struct tag_s2 *b; };
	struct tag_s4 { struct tag_s3 *a; struct tag_s3 *b; };
	struct tag_s5 { struct tag_s4 *a; struct tag_s4 *b; };
	struct tag_s6 { struct tag_s5 *a; struct tag_s5 *b; };
	struct tag_s7 { struct tag_s6 *a; struct tag_s6 *b; };
	struct tag_s8 { struct tag_s7 *a; struct tag_s7 *b; };
	struct tag_s9 { struct tag_s8 *a; struct tag_s8 *b; };
	struct tag_s10 { struct tag_s9 *a; struct tag_s9 *b; };
	extern struct tag_s10 *p_dag;
	extern struct tag_s10 *p_dag;
	(void)p_dag;
}

/*
 * check-name: context-dependent-stmt-expr-tag
 * check-command: sparse -Wno-decl $file
 */
