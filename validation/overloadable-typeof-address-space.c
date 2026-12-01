/*
 * Consecutive typeof() redeclarations of an object in an address space must
 * preserve the address space even when pass_object_size conflict checking
 * resolves typeof() declarations at parse time, and context-dependent
 * typeof() redeclarations must not be prematurely examined at parse time.
 */
#define __percpu __attribute__((noderef, address_space(__percpu)))

static int base_obj;
extern typeof(base_obj) __percpu obj_typeof;
extern typeof(obj_typeof) obj_typeof;

extern int __percpu chain_var;
extern typeof(chain_var) chain_var;
extern typeof(chain_var) chain_var;

extern int __percpu chain_arr[4];
extern typeof(chain_arr) chain_arr;
extern typeof(chain_arr) chain_arr;

extern typeof(undef_for_typeof) ctx_z;
extern typeof(ctx_z) ctx_z;

void use_percpu(int __percpu *p);
void use_plain(int *p);

void test_uses(void);
void test_uses(void)
{
	use_percpu(&obj_typeof);
	use_plain(&obj_typeof);
	use_percpu(&chain_var);
	use_plain(&chain_var);
	use_percpu(chain_arr);
	use_plain(chain_arr);
}

/*
 * check-name: overloadable-typeof-address-space
 *
 * check-error-start
overloadable-typeof-address-space.c:31:20: warning: incorrect type in argument 1 (different address spaces)
overloadable-typeof-address-space.c:31:20:    expected int *p
overloadable-typeof-address-space.c:31:20:    got int [noderef] __percpu *
overloadable-typeof-address-space.c:33:20: warning: incorrect type in argument 1 (different address spaces)
overloadable-typeof-address-space.c:33:20:    expected int *p
overloadable-typeof-address-space.c:33:20:    got int [noderef] __percpu *
overloadable-typeof-address-space.c:35:19: warning: incorrect type in argument 1 (different address spaces)
overloadable-typeof-address-space.c:35:19:    expected int *p
overloadable-typeof-address-space.c:35:19:    got int [noderef] __percpu *
 * check-error-end
 */
