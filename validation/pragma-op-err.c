static void test_malformed_pragma_op(void)
{
	_Pragma ;
	_Pragma()
	_Pragma(123)
	_Pragma("GCC diagnostic push" "extra")
	_Pragma(u "spaced")
#define M_U u
	_Pragma(M_U"GCC diagnostic push")
#define WRAP_P(x) _Pragma(x)
	WRAP_P(M_U"GCC diagnostic push")
}
_Pragma("unterminated"

/*
 * check-name: pragma-op-err
 *
 * check-error-start
pragma-op-err.c:3:9: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:4:9: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:5:17: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:6:39: error: expected ')' after string literal in _Pragma
pragma-op-err.c:7:17: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:9:17: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:11:9: error: _Pragma takes a parenthesized string literal
pragma-op-err.c:13:1: error: unterminated _Pragma(...)
 * check-error-end
 */
