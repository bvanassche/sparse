struct sv {
	int *p;
	volatile int *vp;
};

constexpr volatile int *ok_p = nullptr;
constexpr struct sv ok_sv = { nullptr, nullptr };

typedef volatile int cv_t;
constexpr cv_t bad_td = 1;

void f_vla(int n)
{
	typedef int vla_t[n];
	constexpr vla_t bad_vla = {};
	struct { int a[n]; } bad_svla;
	constexpr struct { int a[n]; } bad_ce_svla = {};
	constexpr int (*bad_vp)[n] = nullptr;

	(void)bad_vla;
	(void)bad_svla;
	(void)bad_ce_svla;
	(void)bad_vp;
}

/*
 * check-name: c23-constexpr-qualifiers-typedef
 * check-command: sparse -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-qualifiers-typedef.c:10:16: error: constexpr variable 'bad_td' cannot have volatile, atomic, or restrict type
c23-constexpr-qualifiers-typedef.c:14:27: warning: Variable length array is used.
c23-constexpr-qualifiers-typedef.c:15:25: error: constexpr variable 'bad_vla' cannot have variably modified type
c23-constexpr-qualifiers-typedef.c:17:40: error: constexpr variable 'bad_ce_svla' cannot have variably modified type
c23-constexpr-qualifiers-typedef.c:18:23: error: constexpr variable 'bad_vp' cannot have variably modified type
 * check-error-end
 */
