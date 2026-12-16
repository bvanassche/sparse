struct S {
	char c;
	void *p;
	long long ll;
};

struct S g = { 1, (void *)0, 2 };

/*
 * check-name: llvm-target-datalayout-i386-x32
 * check-command: sparse-llvm-dis --keep-target --os=linux --arch=i386 -mx32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: target datalayout = "e-p:32:32:32-.*-i64:32:64-
 * check-output-contains: target triple = "i386-unknown-linux-gnu"
 * check-output-contains: @g = global %struct\\.S .*, align 4
 */
