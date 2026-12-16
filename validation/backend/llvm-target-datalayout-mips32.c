struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-mips32
 * check-command: sparse-llvm-dis --keep-target --arch=mips32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "E-m:e-p:32:32-i64:32:64-i128:32-f64:64:64-f128:128"
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
