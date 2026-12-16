struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-ppc64-be
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=ppc64 -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-i64:64-
 * check-output-contains: target triple = "powerpc64-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
