/*
 * expr_has_examined_tag_clone_rec() must read expr->ident_expression (not
 * expr->init_expr) on EXPR_IDENTIFIER nodes inside compound-literal
 * initializers in preamble structs rather than dereferencing a struct ident *
 * and segfaulting.
 */
struct Holder *p1;
struct Dep {
	int a;
};
struct Holder *p2;

/*
 * check-name: preamble-tag-clone-expr-ident
 * check-command: sparse -Wno-decl -include preamble-tag-clone-expr-ident.inc $file
 */
