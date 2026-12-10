/*
 * Redeclaring an external inline function defined in an earlier translation
 * unit must not evaluate that earlier body in this translation unit, and a
 * context-dependent declaration in an earlier translation unit must not
 * suppress reporting a conflicting redeclaration in this translation unit.
 */
extern int other_tu_inline(int x);

extern int ctx_dep_var;
extern long ctx_dep_var;

extern int blk_ctx_dep;
extern long blk_ctx_dep;

/*
 * check-name: extern-redecl-multi-file-isolation
 * check-command: sparse -Wno-decl ./extern-redecl-multi-file-isolation.inc $file
 *
 * check-error-start
extern-redecl-multi-file-isolation.c:10:13: error: symbol 'ctx_dep_var' redeclared with different type (different type sizes):
extern-redecl-multi-file-isolation.c:10:13:    long extern [addressable] [toplevel] ctx_dep_var
extern-redecl-multi-file-isolation.c:9:12: note: previously declared as:
extern-redecl-multi-file-isolation.c:9:12:    int extern [addressable] [toplevel] ctx_dep_var
extern-redecl-multi-file-isolation.c:13:13: error: symbol 'blk_ctx_dep' redeclared with different type (different type sizes):
extern-redecl-multi-file-isolation.c:13:13:    long extern [addressable] [toplevel] blk_ctx_dep
extern-redecl-multi-file-isolation.c:12:12: note: previously declared as:
extern-redecl-multi-file-isolation.c:12:12:    int extern [addressable] [toplevel] blk_ctx_dep
 * check-error-end
 */
