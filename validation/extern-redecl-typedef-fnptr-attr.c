/*
 * Applying function attributes such as noreturn to a function-pointer object
 * declared via a typedef must clone the SYM_PTR instead of mutating the
 * typedef's shared SYM_PTR in place (both within a TU and across -include TUs).
 */
typedef void (*local_fp_t)(void);
__attribute__((noreturn)) local_fp_t lp1;
extern local_fp_t lp2;
extern void (*lp2)(void);

extern fp_t tu2_p2;
extern void (*tu2_p2)(void);

extern cfp_t tu2_cp2;
extern void (* const tu2_cp2)(void);

/*
 * check-name: extern-redecl-typedef-fnptr-attr
 * check-command: sparse -std=gnu11 -Wno-decl -include extern-redecl-typedef-fnptr-attr.inc extern-redecl-typedef-fnptr-attr-tu1.inc $file
 */
