struct S {
	int x;
};

int x = __builtin_choose_expr((struct S *)(1ULL << 63), 1, 2);

/*
 * check-name: __get_expression_value() does not walk pointer base_type into NULL
 * check-command: sparse -Wno-decl $file
 */
