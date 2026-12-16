static void tu1_13(void)
{
	tu_bw_t a = 0;
	struct unrelated13 {
		int z;
	};
	tu_bw_t b = take_bw13(a);
	struct tu_box13 box = { .val = 1, .bval = b };
	tu_bw_t c = ext_bw13;

	_Static_assert(sizeof(a) == sizeof(unsigned short), "tu1 bw");
	_Static_assert(sizeof(box.val) == sizeof(unsigned short), "tu1 box val");
	_Static_assert(sizeof(c) == sizeof(unsigned short), "tu1 ext");
	(void)(box.bval == c);
}
