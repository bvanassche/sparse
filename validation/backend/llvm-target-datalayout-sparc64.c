struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-sparc64
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=sparc64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-i64:64-
 * check-output-contains: target triple = "sparc64-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
