#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

static constexpr be32 CE = (__force be32)4;
struct S_shared { int a[CE]; };
struct S_dead { int a[CE]; };
struct S_sw { int a[CE]; };

static void test(be32 n)
{
	(void)sizeof(int[CE]);
	(void)_Alignof(int[CE]);
	(void)__builtin_types_compatible_p(int[CE], int[4]);
	(void)sizeof(typeof(int[CE]));
	(void)__builtin_object_size((int (*)[CE])0, 0);
	(void)_Alignof(int[n]);
	(void)sizeof(*(int (*)[n])0);
	(void)sizeof(struct S_shared);
	{
		struct S_shared s;
		(void)s;
	}

	/* Dead branch without live use stays suppressed */
	if (0) {
		(void)sizeof(int[CE]);
		(void)sizeof(struct S_dead_only { int a[CE]; });
	}

	/* Tag examined only in dead branch replays once used live */
	if (0)
		(void)sizeof(struct S_dead);
	{
		struct S_dead sd;
		(void)sd;
	}

	switch (0) {
	case 1:
		(void)sizeof(struct S_sw);
	}
	{
		struct S_sw ss;
		(void)ss;
	}
}

typedef int arr_dead_td[CE];

static void test_dead_sizeof_td(void)
{
	if (0)
		(void)sizeof(arr_dead_td);
	arr_dead_td live_arr;

	(void)live_arr;
}

/*
 * check-name: bitwise-array-bound-uneval
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-array-bound-uneval.c:12:26: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:13:28: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:14:48: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:15:33: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:16:46: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:17:28: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:18:15: warning: cast from restricted be32
bitwise-array-bound-uneval.c:6:25: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:7:23: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:8:21: warning: restricted be32 degrades to integer
bitwise-array-bound-uneval.c:49:25: warning: restricted be32 degrades to integer
 * check-error-end
 */
