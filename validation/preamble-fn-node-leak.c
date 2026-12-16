void tu2_check(void)
{
	enum E (*p1)(void) = &f_ret;
	ret_t (*p2)(void) = &f_typeof;

	(void)p1;
	(void)p2;
	(void)f_ret();
	(void)f_typeof();
	_Static_assert(_Alignof(f_ret) == 4, "f_ret align");
	_Static_assert(_Alignof(f_typeof) == 4, "f_typeof align");
}

/*
 * check-name: preamble-fn-node-leak
 * check-command: sparse -std=gnu23 -Waddress-space -Wno-decl -include preamble-fn-node-leak.inc preamble-fn-node-leak-tu1.inc $file
 *
 * check-error-start
preamble-fn-node-leak-tu1.inc:5:15: warning: dereference of noderef expression
preamble-fn-node-leak-tu1.inc:6:15: warning: dereference of noderef expression
 * check-error-end
 */
