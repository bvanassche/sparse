#define __bitwise __attribute__((bitwise))
typedef _Bool __bitwise bw_bool;

_Bool f_const(const bw_bool b)
{
	return b;
}

_Bool f_cast_const(const bw_bool b)
{
	return (_Bool)b;
}

_Bool f_volatile(volatile bw_bool b)
{
	return b;
}

_Bool f_typeof_const(typeof(const bw_bool) b)
{
	return b;
}

_Bool f_atomic(_Atomic bw_bool b)
{
	return b;
}

enum __bitwise eb : _Bool {
	EB_0 = 0,
	EB_1 = 1,
};

_Bool f_enum(enum eb e)
{
	return e;
}

/*
 * check-name: bitwise-bool-qual-cast
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
