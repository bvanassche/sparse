struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-x86_64-m32
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=x86_64 -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-p:32:32:32-
 * check-output-contains: target triple = "i386-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
