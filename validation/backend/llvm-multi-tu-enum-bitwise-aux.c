#define __bitwise __attribute__((bitwise))
enum __bitwise e16 : unsigned short {
	S0 = 0,
};

typeof(~S0) gv_e;

/*
 * check-name: llvm-multi-tu-enum-bitwise-aux
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl backend/llvm-multi-tu-enum-bitwise-aux-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @gv_e = global i32 0, align 4
 */
