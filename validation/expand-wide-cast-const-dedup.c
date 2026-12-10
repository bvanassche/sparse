/*
 * Constant-context lookups via constant_symbol_value() must not re-expand and
 * duplicate diagnostics on ordinary static const initializers, while still
 * folding negative-to-unsigned >64-bit casts in constant expressions.
 */
static const int a = (char)256;
int x[a + 1];
int y[a + 2];
int z[a + 3];

static constexpr unsigned _BitInt(128) w = (unsigned _BitInt(128))-1;
_Static_assert(w == (unsigned _BitInt(128))-1, "wide_const");
_Static_assert(w == (unsigned _BitInt(128))-1, "wide_const_2");

int dag_probe(int v)
{
	const int v0 = v;
	const int v1 = v0 + v0;
	const int v2 = v1 + v1;
	const int v3 = v2 + v2;
	const int v4 = v3 + v3;
	const int v5 = v4 + v4;
	const int v6 = v5 + v5;
	const int v7 = v6 + v6;
	const int v8 = v7 + v7;
	const int v9 = v8 + v8;
	const int v10 = v9 + v9;
	const int v11 = v10 + v10;
	const int v12 = v11 + v11;
	const int v13 = v12 + v12;
	const int v14 = v13 + v13;
	const int v15 = v14 + v14;
	const int v16 = v15 + v15;
	const int v17 = v16 + v16;
	const int v18 = v17 + v17;
	const int v19 = v18 + v18;
	const int v20 = v19 + v19;
	const int v21 = v20 + v20;
	const int v22 = v21 + v21;
	return __builtin_constant_p(v22);
}

/*
 * check-name: expand-wide-cast-const-dedup
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
expand-wide-cast-const-dedup.c:6:28: warning: cast truncates bits from constant value (100 becomes 0)
 * check-error-end
 */
