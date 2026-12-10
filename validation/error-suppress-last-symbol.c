/*
 * An error in the last evaluated symbol must not suppress the warnings
 * reported while expanding and linearizing the other symbols.
 */
void lock(void) __attribute__((context(x, 0, 1)));

void imbalance(int c)
{
	if (c)
		lock();
}

int bad(void)
{
	return undefined_ident;
}

/*
 * check-name: error-suppress-last-symbol
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
error-suppress-last-symbol.c:15:16: error: undefined identifier 'undefined_ident'
error-suppress-last-symbol.c:9:9: warning: context imbalance in 'imbalance' - wrong count at exit
 * check-error-end
 */
