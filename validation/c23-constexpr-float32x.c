constexpr _Float32x ok1 = 0.1;
constexpr _Float32x ok2 = 16777217.0;
constexpr _Float32x ok3 = 0.1f;
constexpr double ok4 = (_Float32x)0.1;
constexpr float ok5 = 0.5;
constexpr float bad1 = 0.1;
constexpr double bad2 = 0.1L;
constexpr _Float32x bad3 = 0.1L;

/*
 * check-name: c23-constexpr-float32x
 * check-description: _Float32x has the rank of float but is binary64
 * check-command: sparse --arch=x86_64 -std=c23 $file
 *
 * check-error-start
c23-constexpr-float32x.c:6:24: error: constexpr initializer not representable in target type
c23-constexpr-float32x.c:7:25: error: constexpr initializer not representable in target type
c23-constexpr-float32x.c:8:28: error: constexpr initializer not representable in target type
 * check-error-end
 */
