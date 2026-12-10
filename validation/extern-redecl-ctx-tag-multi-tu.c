/*
 * context_dependent_tags must stay monotonic across translation units so
 * persistent preamble tags completed in TU1 with context-dependent members
 * (directly or via a nested TU1-local tag) are still recognized as
 * context-dependent by deferred duplicate checks in TU2.
 */
extern int f_pre(struct pre_s p);
extern int f_outer(struct pre_outer p);

/*
 * check-name: extern-redecl-ctx-tag-multi-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./extern-redecl-ctx-tag-multi-tu.inc ./extern-redecl-ctx-tag-multi-tu-tu1.inc $file
 */
