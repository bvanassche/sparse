/*
 * Register cache entries populated on one control-flow branch must be
 * flushed at merge labels so subsequent reads reload from memory.
 */
int if_merge_reload(int c, int y)
{
	int x = 1;

	if (c)
		x = y;
	return x;
}

int loop_merge_reload(int n, int y)
{
	int x = 1;
	int i = 0;

	while (i < n) {
		x = y;
		i++;
	}
	return x;
}

int switch_merge_reload(int c, int y)
{
	int x = 1;

	switch (c) {
	case 0:
		x = y;
		break;
	default:
		break;
	}
	return x;
}

int switch_fallthrough_reload(int c, int y)
{
	int x = 1;

	switch (c) {
	case 0:
		x = y;
	case 1:
		return x;
	default:
		return 0;
	}
}

int goto_merge_reload(int c, int y)
{
	int x = 1;

	if (c)
		goto out;
	x = y;
out:
	return x;
}

/*
 * check-name: compile-i386-cfg-cache
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^if_merge_reload:
 * check-output-contains: ^loop_merge_reload:
 * check-output-contains: ^switch_merge_reload:
 * check-output-contains: ^switch_fallthrough_reload:
 * check-output-contains: ^goto_merge_reload:
 * check-output-pattern(5): movl[[:space:]]*(%esp), %eax[[:space:]]*# return
 * check-output-excludes: ^\\.L0x
 */
