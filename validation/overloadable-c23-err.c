/* C23 0-arg overload ambiguity, auto/typeof_unqual errors, placement warnings, and -Wshadow */
struct s_ov_empty { int x; };
struct s_ov_empty __attribute__((overloadable));

extern int v0(void) __attribute__((overloadable));
extern double v0(...) __attribute__((overloadable));

extern int ov_c23(int) __attribute__((overloadable));
extern double ov_c23(double) __attribute__((overloadable));
extern int pos_c23(const void * __attribute__((pass_object_size(0))) p);

static void test_c23_err(void)
{
	int sh_ov_var = 0;

	(void)sh_ov_var;
	(void)sizeof(int __attribute__((overloadable)));
	(void)v0();
	{
		auto a1 = ov_c23;
		auto a2 = &pos_c23;
		typeof_unqual(&ov_c23) t1;
		(void)a1; (void)a2; (void)t1;
	}
	{
		extern int sh_ov_var(int) __attribute__((overloadable));
		(void)sh_ov_var;
	}
}

/*
 * check-name: overloadable-c23-err
 * check-command: sparse -std=c23 -Wshadow $file
 *
 * check-error-start
overloadable-c23-err.c:3:48: warning: 'overloadable' attribute only applies to functions
overloadable-c23-err.c:17:22: warning: 'overloadable' attribute only applies to functions
overloadable-c23-err.c:26:28: warning: symbol 'sh_ov_var' shadows an earlier one
overloadable-c23-err.c:14:13: originally declared here
overloadable-c23-err.c:18:17: error: call to 'v0' is ambiguous
overloadable-c23-err.c:6:15: candidate function
overloadable-c23-err.c:5:12: candidate function
overloadable-c23-err.c:20:27: error: address of overloaded function 'ov_c23' is ambiguous
overloadable-c23-err.c:9:15: candidate function
overloadable-c23-err.c:8:12: candidate function
overloadable-c23-err.c:21:28: error: cannot take address of function 'pos_c23' with pass_object_size attribute
overloadable-c23-err.c:22:32: error: address of overloaded function 'ov_c23' is ambiguous
overloadable-c23-err.c:9:15: candidate function
overloadable-c23-err.c:8:12: candidate function
 * check-error-end
 */
