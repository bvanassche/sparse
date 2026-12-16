/*
 * A static global whose initializer fails fallback-to-NULL, when referenced in
 * a later static pointer initializer and a function, must materialize a single
 * zeroinitialized object without emitting duplicate warnings or NULL.
 */
struct uf {
	int a;
	union {
		int x;
		long y;
	} u;
};

static struct uf gs = { .a = 1, .u = { .x = 2 } };
static struct uf *ps = &gs;

struct uf *get_gs(void)
{
	return &gs;
}

struct uf **get_ps(void)
{
	return &ps;
}

/*
 * check-name: llvm-static-failed-init-ref
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @gs = private global %struct\\.uf zeroinitializer
 * check-output-contains: @ps = private global \\(%struct\\.uf\\*\\|ptr\\) @gs
 *
 * check-error-start
backend/llvm-static-failed-init-ref.c:14:23: warning: can't initialize type: struct uf static [addressable] [toplevel] gs
 * check-error-end
 */
