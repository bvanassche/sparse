unsigned _BitInt(128) u48_to_u128(unsigned _BitInt(48) x)
{
	return (unsigned _BitInt(128))x;
}

signed _BitInt(128) s48_to_s128(signed _BitInt(48) x)
{
	return (signed _BitInt(128))x;
}

unsigned _BitInt(60) u48_to_u60(unsigned _BitInt(48) x)
{
	return (unsigned _BitInt(60))x;
}

signed _BitInt(60) s48_to_s60(signed _BitInt(48) x)
{
	return (signed _BitInt(60))x;
}

unsigned _BitInt(60) s48_to_u60(signed _BitInt(48) x)
{
	return (unsigned _BitInt(60))x;
}

unsigned _BitInt(70) u65_to_u70(unsigned _BitInt(65) x)
{
	return (unsigned _BitInt(70))x;
}

signed _BitInt(70) s65_to_s70(signed _BitInt(65) x)
{
	return (signed _BitInt(70))x;
}

signed _BitInt(128) s70_to_s128(signed _BitInt(70) x)
{
	return (signed _BitInt(128))x;
}

unsigned _BitInt(128) u70_to_u128(unsigned _BitInt(70) x)
{
	return (unsigned _BitInt(128))x;
}

/*
 * check-name: compile-i386-bitint-widen-cast
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^u48_to_u128:
 * check-output-contains: ^s48_to_s128:
 * check-output-contains: ^u48_to_u60:
 * check-output-contains: ^s48_to_s60:
 * check-output-contains: ^s48_to_u60:
 * check-output-contains: ^u65_to_u70:
 * check-output-contains: ^s65_to_s70:
 * check-output-contains: ^s70_to_s128:
 * check-output-contains: ^u70_to_u128:
 * check-output-pattern(2): andl[[:space:]]*\\$65535,
 * check-output-pattern(3): shll[[:space:]]*\\$16,
 * check-output-pattern(3): sarl[[:space:]]*\\$16,
 * check-output-contains: andl[[:space:]]*\\$268435455,
 * check-output-contains: andl[[:space:]]*\\$1,
 * check-output-contains: andl[[:space:]]*\\$63,
 * check-output-contains: shll[[:space:]]*\\$31,
 * check-output-contains: shll[[:space:]]*\\$26,
 * check-output-excludes: unsupported
 */
