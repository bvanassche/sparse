extern int mix_call(int);
extern double non_fn_sym;

void tu1_call(void)
{
	pre_call_helper();
	(void)mix_call(1);
	(void)non_fn_sym;
}
