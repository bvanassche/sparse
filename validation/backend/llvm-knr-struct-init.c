/*
 * Struct and function-pointer initializers referencing an unprototyped K&R
 * function declaration before its prototyped definition must emit valid IR
 * without crashing in output_fn().
 */
void g();

struct ops {
	void (*fn)();
};

static struct ops g_ops = { g };

void g(int x)
{
	(void)x;
}

/*
 * check-name: llvm-knr-struct-init
 * check-command: sparse-llvm-dis -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_ops = private global %struct\\.ops { \\(.*\\* .*@g.*\\|ptr @g\\) }
 * check-output-contains: define void @g(i32 %ARG1\\.)
 */
