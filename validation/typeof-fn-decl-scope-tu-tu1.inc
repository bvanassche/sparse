static int (*tu1_fp)(int);
inline typeof(*tu1_fp) tu1_iso;
inline int tu1_iso(int x)
{
	return x + 1;
}

extern typeof(*tu1_fp) tu1_plain_ext;
int tu1_plain_ext(int x)
{
	return x + 2;
}
