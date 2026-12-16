/*
 * Shallow-cloned SYM_RESTRICT and SYM_FOULED types must clear ->aux so they
 * do not inherit cached narrower LLVM types from an earlier translation unit.
 */
#define __bitwise __attribute__((bitwise))
typedef _Bool __bitwise bw_bool;
typedef unsigned short __bitwise le16;

typeof(~(le16)0) gv_le16;
typeof(~(bw_bool)0) gv_bool;

/*
 * check-name: llvm-multi-tu-fouled-aux
 * check-command: sparse-llvm-dis -Wno-decl backend/llvm-multi-tu-fouled-aux-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @gv_le16 = global i32 0, align 4
 * check-output-contains: @gv_bool = global i32 0, align 4
 */
