struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-arm-m32
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=arm -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-m:e-p:32:32-
 * check-output-contains: target triple = "armv7-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
