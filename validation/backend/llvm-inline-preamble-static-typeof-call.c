struct __attribute__((packed)) sf {
	int x;
};

int u2(void)
{
	return outer_call() + outer_indirect() + outer_generic();
}

/*
 * check-name: llvm-inline-preamble-static-typeof-call
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl -include backend/llvm-inline-preamble-static-typeof-call.inc backend/llvm-inline-preamble-static-typeof-call-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(3): private global i32 2, align 4
 * check-output-pattern(3): private global i32 8, align 4
 */
