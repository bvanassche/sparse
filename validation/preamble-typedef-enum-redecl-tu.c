/*
 * Examining a redeclared preamble function typedef referencing an incomplete
 * fixed-underlying-type enum must not record a stack-allocated temporary in
 * tu_preamble_nodes[] and trigger stack-use-after-return on TU reset.
 */
fn_t f2;

/*
 * check-name: preamble-typedef-enum-redecl-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include preamble-typedef-enum-redecl-tu.inc preamble-typedef-enum-redecl-tu-tu0.inc preamble-typedef-enum-redecl-tu-tu1.inc $file
 */
