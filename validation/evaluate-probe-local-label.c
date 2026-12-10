/*
 * probe_collect_local_labels_{expr,stmt}() and clone_probe_symbol() must
 * collect local labels inside EXPR_CALL raw_args, EXPR_OFFSETOF->in,
 * EXPR_HAS_ATTRIBUTE->has_attr_sym, STMT_ITERATOR base_type/cleanup, and
 * cloned symbol base types.
 */
static void nop_cleanup(void *p)
{
	(void)p;
}

int test_probe_labels(void)
{
	enum e : unsigned char;
	struct box {
		char pad;
		enum e e;
	};

	auto sz_off = sizeof(char[__builtin_offsetof(
		struct {
			int b;
			int a[({
				__label__ L;
				int v = 1;
				goto L;
				v = 99;
			L:
				v + 1;
			})];
		}, a)]);
	auto sz_ha = sizeof(char[__builtin_has_attribute(
		typeof(int[({
			__label__ L;
			int v = 1;
			goto L;
			v = 99;
		L:
			v + 1;
		})]), aligned) ? 1 : 2]);
	auto sz_iter = sizeof(({
		int r = 0;
		for (int (*p)[({
			__label__ L;
			int v = 1;
			goto L;
			v = 99;
		L:
			v + 1;
		})] __attribute__((cleanup(nop_cleanup))) = (void *)0; 0; )
			r = 1;
		r;
	}));
	auto sz_ce = sizeof(({
		constexpr typeof(({
			__label__ L;
			int v = 1;
			goto L;
			v = 99;
		L:
			v + 1;
		})) ce_v = 7;
		ce_v;
	}));
	auto sz_bos = sizeof(__builtin_object_size(
		&((struct box){
			.pad = ({
				__label__ L;
				int v = 1;
				goto L;
				v = 99;
			L:
				(char)v;
			}),
			.e = (enum e)2,
		}),
		0));

	enum e : unsigned char { E = 1 };
	return (int)(sz_off + sz_ha + sz_iter + sz_ce + sz_bos);
}

/*
 * check-name: evaluate-probe-local-label
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 */
