/*
 * typeof() of a preamble incomplete aligned array must not mistake its typeof
 * initializer for an array initializer or inherit a stale [0 x i8] LLVM cache.
 */
typeof(ext_c) s1 = "hello";

/*
 * check-name: llvm-preamble-aligned-typeof-array
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-aligned-typeof-array.inc $file
 *
 * check-output-ignore
 * check-output-contains: @s1 = global \\[6 x i8\\] c"hello\\\\00", align 4
 * check-output-excludes: @s1 = global \\[0 x i8\\]
 */
