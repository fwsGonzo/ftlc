__asm__(".pushsection .rodata\nsecond_str:\n.asciz \"other\"\n.popsection\n");
__asm__(".pushsection .rodata\n.align 8\n.global other_table\nother_table:\n.quad second_str\n.popsection\n");
extern "C" const char* const name_table[1];
extern "C" const char* const other_table[1];
int main() { return name_table[0][0] == 'f' && other_table[0][0] == 'o' ? 0 : 1; }
