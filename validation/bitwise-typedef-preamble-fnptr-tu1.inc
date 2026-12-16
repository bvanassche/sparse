typedef F *FP;
typedef typeof(F) *FP_typeof;
typedef void F(be32);

void caller1(FP fp, FP_typeof fp2, int x, be32 b)
{
	fp(x);
	fp(b);
	fp2(x);
	fp2(b);
}
