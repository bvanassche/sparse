typedef unsigned int __attribute__((bitwise)) be32;

int test_switch_generic_goto(void)
{
	int r = 0;

	switch (0) {
	case 0:
		(void)_Generic(0, int: ({ goto skip; skip: 1; }));
	case 1:
		r = (int)(be32)1;
		break;
	}
	return r;
}

/*
 * check-name: switch-const-generic-goto
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
switch-const-generic-goto.c:11:27: warning: cast to restricted be32
switch-const-generic-goto.c:11:22: warning: cast from restricted be32
 * check-error-end
 */
