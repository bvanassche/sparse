struct g0_et {
	int x;
};

int g0_et_use1(void)
{
	return g0_et_same() + g0_et_struct() + g0_et_member();
}

/*
 * check-name: multi-tu-gen0-expr-type
 * check-command: test-linearize -Wno-decl -include ./multi-tu-gen0-expr-type.h $file ./multi-tu-gen0-expr-type-b.c
 * check-description: Type expressions in an inline function from an -include
 *	header are copied per translation unit.
 *
 * check-output-ignore
 * check-output-contains: ret\\..*\\$3
 * check-output-excludes: ret\\..*\\$0
 */
