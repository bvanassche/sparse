struct Inner {
	int a;
	int b;
};

struct Outer {
	struct Inner in;
	long long x;
};

struct Outer *ptr;
struct Outer g = { { 1, 2 }, 3 };

struct Outer load_outer(struct Outer *p)
{
	return *p;
}

/*
 * check-name: llvm-struct-ptr-before-nested-val
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct.Outer = type { %struct.Inner, i64 }
 * check-output-contains: @g = global %struct.Outer { %struct.Inner { i32 1, i32 2 }, i64 3 }, align 8
 * check-output-excludes: zeroinitializer
 * check-error-start
 * check-error-end
 */
