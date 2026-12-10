/*
 * An unprototyped redeclaration of a prototyped function preserves the
 * earlier prototype in the composite function type (C11 6.2.7p3), so calls
 * through it must still convert arguments (such as int -> double).
 */
static inline double ud(double d)
{
	return d + 1.0;
}
static inline double ud();

double call_ud(int v)
{
	return ud(v);
}

extern double ext_ud(double d);
extern double ext_ud();

double call_ext_ud(int v)
{
	return ext_ud(v);
}

double call_ext_ud_addr(int v)
{
	return (&ext_ud)(v);
}

double ref_proto(double d);
extern typeof(ref_proto) to_proto;
double to_proto();

double call_to_proto(int v)
{
	return to_proto(v);
}

/*
 * check-name: unprototyped-fn-redecl-call
 * check-command: test-linearize -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(4): scvtf\\.64
 */
