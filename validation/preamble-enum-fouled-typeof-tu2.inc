/* Examine A before bw_t in TU2 (sub-int unsigned short). */
int sz2 = sizeof(A);

_Static_assert(sizeof(bw_t) == 2, "TU2 unsigned short");

bw_t f2(bw_t x)
{
	_Static_assert(_Generic(A, typeof(~x): 1, default: 0),
		       "A must match canonical fouled typeof(~x) in TU2");
	return x & A;
}
