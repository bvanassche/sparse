/*
 * A double literal is rounded once to double, so a value that is not
 * exactly representable as float must be rejected as a constexpr float
 * initializer, even if rounding it first to long double would have made it
 * representable.
 */

constexpr float f1 = 0x1.000001fffffff7fffp0;
constexpr float f2 = 0x1.000002000000080001p0;
constexpr float ok_f = 0x1.000002p0;
constexpr double ok_d = 0x1.0000000000001p0;

/*
 * check-name: c23-constexpr-float-literal-rounding
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-float-literal-rounding.c:8:22: error: constexpr initializer not representable in target type
c23-constexpr-float-literal-rounding.c:9:22: error: constexpr initializer not representable in target type
 * check-error-end
 */
