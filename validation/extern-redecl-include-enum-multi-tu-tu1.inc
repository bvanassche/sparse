enum shared_e : int {
	SHARED_E_ONE = 1,
};

enum gnu_e {
	GNU_E_ONE = 1,
};

int tu1_use_shared_e(void)
{
	return (int)g_shared_e + SHARED_E_ONE + GNU_E_ONE;
}
