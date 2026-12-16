void *direct20(signed _BitInt(20) x)
{
	return (void *)x;
}

/*
 * check-name: compile-i386-bitint-ptr-m32
 * check-command: compile -m32 -Wno-decl -std=gnu23 -Wno-int-to-pointer-cast $file
 *
 * check-output-ignore
 * check-output-contains: shll.*\\$12,
 * check-output-contains: sarl.*\\$12,
 */
