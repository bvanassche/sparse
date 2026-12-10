/*
 * A typeof()-based self-redeclaration in a second translation unit must still
 * inherit the address space and attributes from a -include preamble
 * declaration even when an earlier translation unit also declared the symbol.
 */
extern typeof(shared_pcpu) shared_pcpu;

void use_pcpu(int __percpu *p);

static void use_shared(void)
{
	use_pcpu(&shared_pcpu);
}

/*
 * check-name: redecl-address-space-include
 * check-command: sparse -Wno-decl -include ./redecl-address-space-include.inc $file $file
 */
