/*
 * Fold floating-point divisions by zero in static initializers into the
 * IEEE 754 infinities and NaN instead of rejecting the initializer.
 */
double pinf = 1.0 / 0.0;
double ninf = -1.0 / 0.0;
double qnan = 0.0 / 0.0;
float ninf_f = 1.0f / -0.0f;

/*
 * check-name: llvm-float-div-zero
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @pinf = global double \\(+inf\\|0x7FF0000000000000\\)
 * check-output-contains: @ninf = global double \\(-inf\\|0xFFF0000000000000\\)
 * check-output-contains: @qnan = global double \\(+qnan\\|0x7FF8000000000000\\)
 * check-output-contains: @ninf_f = global float \\(-inf\\|0xFFF0000000000000\\)
 *
 * check-error-start
backend/llvm-float-div-zero.c:5:19: warning: division by zero
backend/llvm-float-div-zero.c:6:20: warning: division by zero
backend/llvm-float-div-zero.c:7:19: warning: division by zero
backend/llvm-float-div-zero.c:8:21: warning: division by zero
 * check-error-end
 */
