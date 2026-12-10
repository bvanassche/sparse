/*
 * Symbols with external linkage are shared between the translation units
 * that are processed by a single sparse invocation. A declaration in a
 * header file that is included from two translation units must not be
 * reported as a conflict with itself.
 */
typedef unsigned int __attribute__((bitwise)) gfp_t;

extern gfp_t flags;
char *dup(const char *s, gfp_t gfp);
extern gfp_t *flags_ptr;

/*
 * check-name: extern-redecl-multi-file
 * check-command: sparse $file $file
 */
