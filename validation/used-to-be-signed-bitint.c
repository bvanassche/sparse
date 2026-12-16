signed _BitInt(5) get_s5(void);
unsigned _BitInt(5) get_u5(void);

int warn_s5_to_u5(void)
{
	unsigned _BitInt(5) u = get_s5();

	return u < 0uwb;
}

int dead_s5_to_u5(void)
{
	unsigned _BitInt(5) u = get_s5();

	if (0)
		return u < 0uwb;
	return 0;
}

int ok_u5(void)
{
	unsigned _BitInt(5) u = get_u5();

	return u < 0uwb;
}

/*
 * check-name: used-to-be-signed-bitint
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
used-to-be-signed-bitint.c:8:20: warning: unsigned value that used to be signed checked against zero?
used-to-be-signed-bitint.c:6:39: signed value source
 * check-error-end
 */
