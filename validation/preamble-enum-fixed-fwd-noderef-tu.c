int (*fp1)(enum E *) = deref_e;

/*
 * check-name: preamble-enum-fixed-fwd-noderef-tu
 * check-command: sparse -std=gnu23 -Waddress-space -Wno-decl -include preamble-enum-fixed-fwd-noderef-tu.inc $file preamble-enum-fixed-fwd-noderef-tu1.inc
 *
 * check-error-start
preamble-enum-fixed-fwd-noderef-tu1.inc:7:19: warning: cast removes address space '<asn:1>' of expression
preamble-enum-fixed-fwd-noderef-tu1.inc: note: in included file (through builtin):
preamble-enum-fixed-fwd-noderef-tu.inc:5:17: warning: dereference of noderef expression
 * check-error-end
 */
