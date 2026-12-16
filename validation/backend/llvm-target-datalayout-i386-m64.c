struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-i386-m64
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=i386 -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-p:64:64:64-.*-i64:64:64-
 * check-output-contains: target triple = "x86_64-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 8
 */
