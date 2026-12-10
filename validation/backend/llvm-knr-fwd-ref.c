/*
 * Referencing an unprototyped function declaration before its compatible
 * prototyped definition must not crash sparse-llvm in output_fn() when
 * naming the definition's parameters.
 */
void g();

void *get_g(void)
{
	return (void *)g;
}

void g(int x)
{
	(void)x;
}

float kf(double);

float (*get_kf(void))(double)
{
	return kf;
}

float call_kf(double d)
{
	return kf(d);
}

float kf(a)
	float a;
{
	return a * 2.0f;
}

float call_kf_after(float f)
{
	return kf(f);
}

/*
 * check-name: llvm-knr-fwd-ref
 * check-command: sparse-llvm-dis -std=gnu11 -Wno-decl -Wno-old-style-definition $file
 * check-output-ignore
 * check-output-contains: define void @g(i32 %ARG1\\.)
 * check-output-contains: define float @kf(double %ARG1\\.)
 * check-output-contains: fptrunc double %ARG1\\. to float
 * check-output-contains: fpext float %ARG1\\. to double
 * check-output-pattern(2): call float @kf(double
 */
