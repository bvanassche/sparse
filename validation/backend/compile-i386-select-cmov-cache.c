int sel32(int c, int a, int b)
{
	int r = c ? a : b;
	return r + a;
}

/*
 * check-name: compile-i386-select-cmov-cache
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: cmovz[[:space:]]*%ecx, %edx
 * check-output-pattern(2): movl[[:space:]]*16(%esp),
 * check-output-contains: addl[[:space:]]*%eax, %edx\\|addl[[:space:]]*%edx, %eax
 * check-output-excludes: addl[[:space:]]*%edx, %edx
 */
