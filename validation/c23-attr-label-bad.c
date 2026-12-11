void f(int x)
{
	[[123]] L:
	;
	switch (x) {
	[[123]] case 1:
		break;
	}
}

/*
 * check-name: c23-attr-label-bad
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-attr-label-bad.c:3:11: error: expected attribute name
c23-attr-label-bad.c:3:11: error: Expected ] at end of attribute specifier
c23-attr-label-bad.c:3:11: error: got 123
c23-attr-label-bad.c:6:11: error: expected attribute name
c23-attr-label-bad.c:6:11: error: Expected ] at end of attribute specifier
c23-attr-label-bad.c:6:11: error: got 123
 * check-error-end
 */
