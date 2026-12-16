void *direct5(signed _BitInt(5) x)
{
	return (void *)x;
}

void *direct37(signed _BitInt(37) x)
{
	return (void *)x;
}

/*
 * check-name: compile-i386-bitint-ptr
 * check-command: compile -m64 -Wno-decl -std=gnu23 -Wno-int-to-pointer-cast $file
 *
 * check-output-ignore
 * check-output-pattern(2): shll.*\\$27,
 * check-output-pattern(2): sarl.*\\$27,
 */
