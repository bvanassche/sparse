/*
 * effective_int_width() must return 1 for enum : bool (and enum __bitwise : bool)
 * so comparisons against out-of-range constants fold cleanly and switch
 * lowering does not emit duplicate i1 cases into LLVM.
 */
enum eb : bool { EB0, EB1 };
enum __attribute__((bitwise)) eb_bw : bool { EBW0, EBW1 };

int eq2(enum eb a)
{
	return a == 2;
}

int sw(enum eb a)
{
	switch (a) {
	case 0:
		return 10;
	case 1:
		return 20;
	case 2:
		return 30;
	}
	return 0;
}

int sw_bw(enum eb_bw a)
{
	switch ((__attribute__((force)) int)a) {
	case 0:
		return 1;
	case 1:
		return 2;
	case 2:
		return 3;
	}
	return 0;
}

/*
 * check-name: llvm-enum-bool-cmp-switch
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @eq2(i1
 * check-output-contains: ret i32 0
 * check-output-excludes: icmp eq i1 %ARG1\\., false
 */
