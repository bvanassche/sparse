struct Flex {
	int n;
	int a[];
};

typedef typeof((struct Flex[2]){ { 1 } }) T1;
typedef typeof((struct Flex[]){ { 1 } }) T2;

int err_fn(void)
{
	(void)undef_id;
	(void)sizeof(T1);
	(void)sizeof(T2);
	return 0;
}

int live_fn(void)
{
	T1 *p1 = nullptr;
	T2 *p2 = nullptr;

	return (int)(sizeof(T1) + sizeof(T2) + sizeof(*p1) + sizeof(*p2));
}

/*
 * check-name: replay-typeof-array-posterr
 * check-command: sparse -std=gnu23 -Wvla -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
replay-typeof-array-posterr.c:11:15: error: undefined identifier 'undef_id'
replay-typeof-array-posterr.c:6:28: warning: array of flexible structures
replay-typeof-array-posterr.c:7:28: warning: array of flexible structures
 * check-error-end
 */
