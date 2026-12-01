struct Gen0TypeofInc {
	double x;
};

_Static_assert(sizeof(gen0_typeof_var) == sizeof(double), "typeof leaked TU1 size");
_Static_assert(sizeof(gen0_typeof_var2) == sizeof(double), "second typeof wrapper leaked TU1 size");
_Static_assert(sizeof(gen0_typeof_arr) == 2 * sizeof(double), "typeof array wrapper leaked TU1 size");
_Static_assert(sizeof(gen0_typeof_uvar) == sizeof(double), "typeof_unqual leaked TU1 size");
_Static_assert(sizeof(gen0_typeof_fv1) == sizeof(double), "typeof member expr leaked TU1 ctype");
_Static_assert(sizeof(gen0_typeof_fv2) == sizeof(double), "second typeof member wrapper leaked TU1");

void tu2_need_no_cap(void) __attribute__((requires_capability(gen0_typeof_var)));

/*
 * check-name: thread-safety-multi-tu-gen0-typeof-b
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-typeof.h $file
 *
 * check-error-start
thread-safety-multi-tu-gen0-typeof-b.c:12:43: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct Gen0TypeofInc'
 * check-error-end
 */
