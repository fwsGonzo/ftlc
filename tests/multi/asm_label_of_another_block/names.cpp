// A label that is not .global can be used by every asm of its file, also when another file follows.
__asm__(".pushsection .rodata\nfirst_str:\n.asciz \"first\"\n.popsection\n");
__asm__(".pushsection .rodata\n.align 8\n.global name_table\nname_table:\n.quad first_str\n.popsection\n");
