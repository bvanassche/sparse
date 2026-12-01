/* C23: Pragma-only -Wthread-safety-attributes must preserve union array provenance */
struct __attribute__((capability("mutex"))) M { int d; };
union u {
	struct M mu1[2];
	struct M mu2[2];
};

#pragma GCC diagnostic warning "-Wthread-safety-attributes"
extern int f(union u *p)
	__attribute__((try_acquire_capability(1, p->mu1[0]),
		       try_acquire_capability(0, p->mu2[0])));

/*
 * check-name: pragma-diagnostic-ts-attr-only
 * check-command: sparse -Wno-decl $file
 */
