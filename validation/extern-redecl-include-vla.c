/*
 * Redeclared -include preamble prototype-scope VLAs referencing forward C23
 * fixed-type enums must re-examine address space and element alignment once
 * the main translation unit completes the enum.
 */
enum ef_as : unsigned char {
	AS_A = 1,
} __as1;

void ok_call(int n, void __as1 *vp)
{
	take_ptr_vla_as(n, vp);
	take_ptr_fixed_as(n, vp);
}

void bad_call(int n, void *vp)
{
	take_ptr_vla_as(n, vp);
	take_ptr_fixed_as(n, vp);
}

enum ef_al : unsigned char {
	AL_A = 1,
} __attribute__((aligned(16)));

void call_al(int n, enum ef_al (*pv)[n], enum ef_al (*pf)[4])
{
	take_ptr_vla_al(n, pv);
	take_ptr_fixed_al(n, pf);
}

/*
 * check-name: extern-redecl-include-vla
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla -include ./extern-redecl-include-vla.inc $file
 *
 * check-error-start
extern-redecl-include-vla.c:18:28: warning: incorrect type in argument 2 (different address spaces)
extern-redecl-include-vla.c:18:28:    expected unsigned char enum ef_as <asn:1> ( *p )[0]
extern-redecl-include-vla.c:18:28:    got void *vp
extern-redecl-include-vla.c:19:30: warning: incorrect type in argument 2 (different address spaces)
extern-redecl-include-vla.c:19:30:    expected unsigned char enum ef_as <asn:1> ( *p )[4]
extern-redecl-include-vla.c:19:30:    got void *vp
extern-redecl-include-vla.c: note: in included file (through builtin):
./extern-redecl-include-vla.inc:11:44: error: size of array element is not a multiple of its alignment
extern-redecl-include-vla.c:26:37: error: size of array element is not a multiple of its alignment
./extern-redecl-include-vla.inc:13:46: error: size of array element is not a multiple of its alignment
extern-redecl-include-vla.c:26:58: error: size of array element is not a multiple of its alignment
 * check-error-end
 */
