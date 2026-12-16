/*
 * Replaying a suppressed typeof() expression that hits an error mid-replay
 * must not clear pending inner type warnings (S4-2), and replaying a probed
 * VLA error must neither duplicate the error nor drop enclosing struct
 * pending warnings (S4-3).
 */
struct Flex {
	int n;
	int a[];
};

typedef typeof(*(sizeof(undef_id1), (struct Flex (*)[2])0)) T_dead;
typedef typeof(*(sizeof(undef_id2), (struct Flex (*)[2])0)) T_live;

int f0(void)
{
	return 0 ? (int)sizeof(T_dead) : 0;
}

int f1(void)
{
	(void)sizeof(T_dead);
	return 0;
}

int f2(void)
{
	(void)sizeof(T_live);
	return 0;
}

int f3(void)
{
	return (int)(sizeof(T_dead) + sizeof(T_live));
}

struct Inner {
	int bad_arr[undef_id3];
	struct Flex arr[2];
};

struct Outer {
	struct Inner in;
};

int g0(int n)
{
	return (int)sizeof(char[n + (int)sizeof(struct Inner)]);
}

int g1(void)
{
	struct Outer o;

	return (int)sizeof(o);
}

int g2(void)
{
	struct Outer o;

	return (int)sizeof(o);
}

/*
 * check-name: replay-mid-error-keep-warn
 * check-command: sparse -std=gnu23 -Wflexible-array-array -Wno-vla -Wno-decl $file
 *
 * check-error-start
replay-mid-error-keep-warn.c:12:25: error: undefined identifier 'undef_id1'
replay-mid-error-keep-warn.c:12:53: warning: array of flexible structures
replay-mid-error-keep-warn.c:13:25: error: undefined identifier 'undef_id2'
replay-mid-error-keep-warn.c:13:53: warning: array of flexible structures
replay-mid-error-keep-warn.c:38:21: error: undefined identifier 'undef_id3'
replay-mid-error-keep-warn.c:38:21: error: bad constant expression type
replay-mid-error-keep-warn.c:38:13: error: flexible array member 'bad_arr' is not last
replay-mid-error-keep-warn.c:39:24: warning: array of flexible structures
 * check-error-end
 */
