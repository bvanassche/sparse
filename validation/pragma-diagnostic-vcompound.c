#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Weverything"
#if PRAGMA_DIAG_VCOMPOUND_UNDEFINED
#endif
#pragma GCC diagnostic pop

struct pdv { int a; long b; };
struct pdv pdv_var;

/*
 * check-name: pragma diagnostic: an ignored warning does not silence -vcompound
 * check-command: sparse -Wundef -Wno-decl -vcompound $file
 *
 * check-error-start
pragma-diagnostic-vcompound.c:8:12: struct pdv [addressable] [toplevel] pdv_var: compound size 16, alignment 8
 * check-error-end
 */
