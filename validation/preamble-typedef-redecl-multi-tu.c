/*
 * Direct and deferred typedef redeclarations of TU-dependent preamble
 * typedefs in TU1 must refresh the preamble typedef via
 * refresh_preamble_fn_sig() before examining or cloning it so TU2 still sees
 * the unmodified preamble typedef type.
 */
_Static_assert(sizeof(td_a) == sizeof(int), "TU2 td_a must still be int");
_Static_assert(sizeof(td_b) == sizeof(int), "TU2 td_b must still be int");

/*
 * check-name: preamble-typedef-redecl-multi-tu
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include preamble-typedef-redecl-multi-tu.inc preamble-typedef-redecl-multi-tu-tu1.inc $file
 */
