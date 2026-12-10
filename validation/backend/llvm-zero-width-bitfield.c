/*
 * LLVM does not support zero-width integer types. The LLVM type of a
 * struct with bitfields, including zero-width bitfields, must have the
 * size computed by sparse.
 */
struct zw {
	char a;
	int :0;
	char b;
};

struct bf {
	int a:3;
	int b:5;
};

struct zw gzw;
struct bf gbf;

struct outer {
	char c;
	struct bf b;
};

struct outer arr[2];

int get_b(struct zw *p)
{
	return p->b;
}

/*
 * check-name: llvm-zero-width-bitfield
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.zw = type { \\[5 x i8\\] }
 * check-output-contains: %struct\\.bf = type { \\[4 x i8\\] }
 * check-output-contains: %struct\\.outer = type { \\[8 x i8\\] }
 * check-output-contains: @arr = global \\[2 x %struct\\.outer\\] zeroinitializer
 * check-output-contains: getelementptr inbounds i8, \\(i8\\* %.*\\|ptr %ARG1\\.\\), i64 4
 * check-output-excludes: [[:space:]]i0\\([^0-9]\\|$\\)
 */
