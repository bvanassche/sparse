struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-ppc32
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=ppc32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-p:32:32-i64:32:64-i128:32-n32"
 * check-output-contains: target triple = "powerpc-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
