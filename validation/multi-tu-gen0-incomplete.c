/* This TU never completes 'struct g0_inc' but does examine both typedefs. */
struct __attribute__((capability("mutex"))) g0_inc;
void g0_inc_lock(g0_inc_t *p) __attribute__((acquire_capability(p)));
typedef struct g0_inc g0_inc_arr_t[2];

/*
 * check-name: multi-tu-gen0-incomplete
 * check-command: sparse -std=c11 -Wno-decl -include ./multi-tu-gen0-incomplete.h $file ./multi-tu-gen0-incomplete-b.c
 * check-description: Types from an -include header that one TU examines
 *	while incomplete can still be completed by the next TU.
 */
