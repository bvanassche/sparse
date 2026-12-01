struct __attribute__((capability("mutex"))) Gen0TypeofInc {
	int x;
	int y;
};

int tu1_typeof_sz(void)
{
	return (int)(sizeof(gen0_typeof_var) + sizeof(gen0_typeof_var2) +
		     sizeof(gen0_typeof_arr) + sizeof(gen0_typeof_uvar) +
		     sizeof(gen0_typeof_fv1) + sizeof(gen0_typeof_fv2));
}

/*
 * check-name: thread-safety-multi-tu-gen0-typeof
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety -include ./thread-safety-multi-tu-gen0-typeof.h $file ./thread-safety-multi-tu-gen0-typeof-b.c
 *
 * check-error-start
./thread-safety-multi-tu-gen0-typeof-b.c:12:43: warning: 'requires_capability' attribute requires arguments whose type is annotated with 'capability' attribute; type here is 'struct Gen0TypeofInc'
 * check-error-end
 */
