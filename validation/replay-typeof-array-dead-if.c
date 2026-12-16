struct Flex {
	int n;
	int a[];
};

int dead_then_live_typeof(int n)
{
	typedef typeof((struct Flex[2]){ { 1 } }) T1;
	typedef typeof((struct Flex[]){ { 1 } }) T2;
	typedef typeof(*(int (*)[n])0) T3;

	if (0)
		return (int)(sizeof(T1) + sizeof(T2) + sizeof(T3));
	return (int)(sizeof(T1) + sizeof(T2) + sizeof(T3));
}

/*
 * check-name: replay-typeof-array-dead-if
 * check-command: sparse -std=gnu23 -Wvla -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
replay-typeof-array-dead-if.c:8:36: warning: array of flexible structures
replay-typeof-array-dead-if.c:9:36: warning: array of flexible structures
replay-typeof-array-dead-if.c:10:34: warning: Variable length array is used.
 * check-error-end
 */
