/*
 * Examining a pointer to a deferred aligned typeof typedef in TU1 must not
 * leak pointee alignment onto SYM_PTR in TU2.
 */
struct LocalPA {
	char c;
	dp64_pa_t p;
};
_Static_assert(_Alignof(dp64_pa_t) == _Alignof(void *), "dp64_pa_t align");
_Static_assert(sizeof(struct LocalPA) == 2 * sizeof(void *), "LocalPA size");

/*
 * check-name: typeof-nested-ptr-align-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-ptr-align-tu.inc ./typeof-nested-ptr-align-tu-tu1.inc $file
 */
