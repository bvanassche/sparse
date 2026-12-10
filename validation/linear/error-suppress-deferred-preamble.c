/*
 * An expand error in the last symbol of a translation unit must not suppress
 * warnings in deferred preamble static inline functions instantiated afterwards
 * by test-linearize.
 */
static inline int tu_hook(void)
{
	return 1 / 0;
}

int bad_last(int x, int y)
{
	switch (x) {
	case y:
		return 1;
	}
	return 0;
}

/*
 * check-name: error-suppress-deferred-preamble
 * check-command: test-linearize -Wno-decl -include linear/error-suppress-deferred-preamble.inc $file
 *
 * check-output-ignore
 * check-error-start
linear/error-suppress-deferred-preamble.c:14:14: error: Expected constant expression in case statement
linear/error-suppress-deferred-preamble.c:8:18: warning: division by zero
 * check-error-end
 */
