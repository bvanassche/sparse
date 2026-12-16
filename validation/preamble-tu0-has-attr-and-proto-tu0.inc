int tu0_probe_attr(void)
{
	return __builtin_has_attribute(struct box2_attr, aligned);
}

_Static_assert(sizeof(struct box2_attr) == 8 &&
	       sizeof(struct box2_kr) == 8 &&
	       sizeof(struct box2_tp) == 8, "tu0");
