static constexpr int ux = 2;
static auto uy = 2;

int get_u(void)
{
	return ux + uy;
}

/*
 * check-name: c23-underspec-multi-tu
 * check-command: sparse -std=c23 -Wno-decl c23-underspec-multi-tu-tu1.inc $file
 */
