static void f(void)
{
	extern int x;
	int g(void);

	(void)x;
	(void)g;
}

static void h(void)
{
	extern int x;

	(void)x;
}

/*
 * check-name: c2xml-block-extern
 * check-command: c2xml $file
 *
 * check-output-start
<?xml version="1.0" encoding="UTF-8"?>
<parse>
  <symbol type="node" id="_0" ident="f" file="c2xml-block-extern.c" start-line="1" start-col="13" end-line="8" end-col="1" static="1" toplevel="1" bit-size="-1" alignment="0" offset="0" base-type="_1"/>
  <symbol type="function" id="_1" file="c2xml-block-extern.c" start-line="1" start-col="14" end-line="2" end-col="1" bit-size="-1" alignment="0" offset="0" base-type-builtin="void"/>
  <symbol type="node" id="_2" ident="h" file="c2xml-block-extern.c" start-line="10" start-col="13" end-line="15" end-col="1" static="1" toplevel="1" bit-size="-1" alignment="0" offset="0" base-type="_3"/>
  <symbol type="function" id="_3" file="c2xml-block-extern.c" start-line="10" start-col="14" end-line="11" end-col="1" bit-size="-1" alignment="0" offset="0" base-type-builtin="void"/>
</parse>
 * check-output-end
 */
