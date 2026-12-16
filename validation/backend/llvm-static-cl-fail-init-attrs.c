struct uf {
	union {
		double d;
		long b;
	} u;
	int c;
};

const void *f_tls(void)
{
	return &(static _Thread_local _Alignas(32) struct uf){ { .d = 1.5 }, 2 };
}

const void *f_const(void)
{
	return &(static const struct uf){ { .d = 1.5 }, 2 };
}

struct uf *const *f_pp(void)
{
	return &(static struct uf *const){
		&(static struct uf){ { .d = 1.5 }, 2 }
	};
}

/*
 * check-name: llvm-static-cl-fail-init-attrs
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: private thread_local global %struct\\.uf zeroinitializer, align 32
 * check-output-contains: private constant %struct\\.uf zeroinitializer
 * check-output-contains: private constant ptr @
 * check-output-excludes: ptr null
 * check-error-ignore
 */
