/*
 * When a -include preamble contains both a block-scope extern declaration and
 * a file-scope extern declaration of the same symbol, and an earlier
 * translation unit also declares that symbol at file scope, a later
 * translation unit must still link to the preamble's file-scope declaration
 * rather than stopping at the preamble's NS_BLOCK_EXTERN entry.
 */
int x = 1;
int (*fp)(long);
extern int (*fp2)(long);

/*
 * check-name: extern-redecl-block-include
 * check-command: sparse -include ./extern-redecl-block-include.inc ./extern-redecl-block-include-tu1.inc $file
 *
 * check-error-start
extern-redecl-block-include.c:9:5: error: symbol 'fp' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block-include.c:9:5:    int ( *[addressable] [toplevel] fp )( ... )
extern-redecl-block-include.c: note: in included file:
./extern-redecl-block-include-tu1.inc:2:12: note: previously declared as:
./extern-redecl-block-include-tu1.inc:2:12:    int ( *extern [addressable] [toplevel] fp )( ... )
extern-redecl-block-include.c:10:12: error: symbol 'fp2' redeclared with different type (incompatible argument 1 (different type sizes)):
extern-redecl-block-include.c:10:12:    int ( *extern [addressable] [toplevel] fp2 )( ... )
extern-redecl-block-include.c: note: in included file (through builtin):
./extern-redecl-block-include.inc:14:12: note: previously declared as:
./extern-redecl-block-include.inc:14:12:    int ( *extern [addressable] [toplevel] fp2 )( ... )
 * check-error-end
 */
