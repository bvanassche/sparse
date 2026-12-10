/*
 * A mode attribute that follows a declarator only applies to that
 * declarator while a mode attribute in the declaration specifiers applies
 * to all declarators.
 */
int ma __attribute__((mode(QI))), *mb, mc;
_Static_assert(sizeof(ma) == 1, "ma");
_Static_assert(sizeof(mc) == sizeof(int), "mc");

int __attribute__((mode(QI))) md, me;
_Static_assert(sizeof(me) == 1, "me");

struct S {
	int sa __attribute__((mode(QI))), *sb, sc;
	int __attribute__((mode(QI))) sd, se;
};
_Static_assert(sizeof(((struct S *)0)->sc) == sizeof(int), "sc");
_Static_assert(sizeof(((struct S *)0)->se) == 1, "se");

void f(void)
{
	int la __attribute__((mode(QI))), *lb, lc;
	_Static_assert(sizeof(lc) == sizeof(int), "lc");
}

/*
 * check-name: attr-mode-comma
 * check-command: sparse -Wno-decl $file
 */
