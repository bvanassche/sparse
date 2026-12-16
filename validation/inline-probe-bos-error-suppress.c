typedef unsigned int __attribute__((bitwise)) bw_t;

static inline int f_bos_bw(void)
{
	static int a[(int)(bw_t)1];

	return (int)sizeof(a);
}

static inline int f_bos_void(void)
{
	static int a[(void)0];

	return (int)sizeof(a);
}

static inline int f_bos_typeof(void)
{
	static typeof(1 ? (int *)0 : (float *)0) x = 0;

	return x != 0;
}

unsigned long test_bos_bw(void)
{
	char buf[8];

	return __builtin_object_size(buf, f_bos_bw());
}

unsigned long test_bos_void(void)
{
	char buf[8];

	return __builtin_object_size(buf, f_bos_void());
}

unsigned long test_bos_typeof(void)
{
	char buf[8];

	return __builtin_object_size(buf, f_bos_typeof());
}

int test_live_followup(void)
{
	return f_bos_bw() + f_bos_void() + f_bos_typeof();
}

/*
 * check-name: inline-probe-bos-error-suppress
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
inline-probe-bos-error-suppress.c:19:25: error: incompatible types in conditional expression (different base types):
inline-probe-bos-error-suppress.c:19:25:    int *
inline-probe-bos-error-suppress.c:19:25:    float *
inline-probe-bos-error-suppress.c:5:28: warning: cast to restricted bw_t
inline-probe-bos-error-suppress.c:5:23: warning: cast from restricted bw_t
inline-probe-bos-error-suppress.c:12:23: error: size of array has non-integer type
inline-probe-bos-error-suppress.c:19:54: warning: incorrect type in initializer (invalid types)
inline-probe-bos-error-suppress.c:19:54:    expected bad type static x
inline-probe-bos-error-suppress.c:19:54:    got int
inline-probe-bos-error-suppress.c:21:18: error: incompatible types for operation (!=):
inline-probe-bos-error-suppress.c:21:18:    bad type static x
inline-probe-bos-error-suppress.c:21:18:    int
inline-probe-bos-error-suppress.c:21:18: error: incompatible types for operation (!=):
inline-probe-bos-error-suppress.c:21:18:    bad type static x
inline-probe-bos-error-suppress.c:21:18:    int
 * check-error-end
 */
