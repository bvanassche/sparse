struct bs {
	_BitInt(20) a : 10;
	unsigned _BitInt(40) b : 20;
	_BitInt(10) c : 6;
};

_Static_assert(_Generic(+((struct bs *)0)->c,
			_BitInt(10): 1, default: 0) == 1, "_BitInt(10) bitfield unary +");
_Static_assert(_Generic(+((struct bs *)0)->a,
			_BitInt(20): 1, default: 0) == 1, "_BitInt(20) bitfield unary +");
_Static_assert(_Generic(+((struct bs *)0)->b,
			unsigned _BitInt(40): 1, default: 0) == 1, "unsigned _BitInt(40) bitfield unary +");

/*
 * check-name: c23-bitint-bitfield-promote
 * check-command: sparse -std=c23 -Wno-decl $file
 */
