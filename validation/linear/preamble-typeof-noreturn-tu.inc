enum E : unsigned char;

void real_die_int(int);
void real_die_ll(long long);

extern typeof(*(__builtin_choose_expr(_Alignof(enum E) == 16,
				      real_die_ll,
				      real_die_int)))
	__attribute__((noreturn)) die_fn;
