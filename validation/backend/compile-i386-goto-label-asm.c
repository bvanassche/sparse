/*
 * Verify computed gotos with label values (including reassigned locals) and
 * inline asm warning handling in compile-i386.
 */
int goto_label_val(int c)
{
	void *p = &&l0;

	if (c)
		p = &&l1;
	goto *p;
l0:
	return 1;
l1:
	return 2;
}

void inline_asm_stmt(int x)
{
	__asm__ volatile("" : : "r"(x));
}

/*
 * check-name: compile-i386-goto-label-asm
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): jmp[[:space:]][[:space:]]*\\*%eax
 * check-output-contains: \\.LS0x
 * check-output-excludes: goto \\*v
 * check-output-excludes: asm( \\.\\.\\.\\. )
 * check-output-excludes: movl[[:space:]][[:space:]]*\\$\\.LS.*, \\$\\.LS
 *
 * check-error-start
backend/compile-i386-goto-label-asm.c:20:9: warning: inline asm not supported
 * check-error-end
 */
