int f(int x, int y)
{
	switch (x) {
	case y:
		return 1;
	}
	return 0;
}

/*
 * check-name: sparsec-error-exit
 * check-command: sparsec -Wno-decl -c $file -o tmp.o
 * check-exit-value: 1
 *
 * check-error-start
backend/sparsec-error-exit.c:4:14: error: Expected constant expression in case statement
 * check-error-end
 */
