typedef typeof(no_such_ident) __attribute__((bitwise)) bw_err;

int f_err(bw_err x)
{
	return (int)~x + (int)-x + (int)+x;
}

/*
 * check-name: errored deferred typeof bitwise unary ops do not crash
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-deferred-bitwise-error-unop.c:1:16: error: undefined identifier 'no_such_ident'
typeof-deferred-bitwise-error-unop.c:5:21: error: incompatible type for operation (~):
typeof-deferred-bitwise-error-unop.c:5:21:    restricted bw_err [usertype] x
typeof-deferred-bitwise-error-unop.c:5:31: error: incompatible type for operation (-):
typeof-deferred-bitwise-error-unop.c:5:31:    restricted bw_err [usertype] x
typeof-deferred-bitwise-error-unop.c:5:41: error: incompatible type for operation (+):
typeof-deferred-bitwise-error-unop.c:5:41:    restricted bw_err [usertype] x
 * check-error-end
 */
