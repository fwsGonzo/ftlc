// MIT License, see LICENSE
// Copyright (c) 2026 Rysana, Inc.

#define __FTL_FENV(op, p) __builtin_ftl_asm(22 | (op) << 8, 0, (p))
int fegetround(void) {
  unsigned c;
  __FTL_FENV(2, &c);
  return (int)c;
}
int fesetround(int r) {
  unsigned c = (unsigned)r;
  if (c > 3) return 1;
  __FTL_FENV(3, &c);
  return 0;
}
int fetestexcept(int e) {
  unsigned s;
  __FTL_FENV(0, &s);
  return (int)(s & (unsigned)e & 0x1f);
}
int feclearexcept(int e) {
  unsigned s;
  __FTL_FENV(0, &s);
  s &= ~((unsigned)e & 0x1f);
  __FTL_FENV(1, &s);
  return 0;
}
int feraiseexcept(int e) {
  unsigned s;
  __FTL_FENV(0, &s);
  s |= (unsigned)e & 0x1f;
  __FTL_FENV(1, &s);
  return 0;
}
int fegetenv(fenv_t* e) {
  unsigned c, s;
  __FTL_FENV(2, &c);
  __FTL_FENV(0, &s);
  *e = c << 5 | s;
  return 0;
}
int fesetenv(const fenv_t* e) {
  unsigned v = e == (const fenv_t*)-1L ? 0 : *e, c = v >> 5 & 7, s = v & 0x1f;
  __FTL_FENV(3, &c);
  __FTL_FENV(1, &s);
  return 0;
}
int feholdexcept(fenv_t* e) {
  unsigned s = 0;
  fegetenv(e);
  __FTL_FENV(1, &s);
  return 0;
}
int fegetexcept(void) { return 0; }
int feenableexcept(int e) { return e & 0x1f ? -1 : 0; }
int fedisableexcept(int e) {
  (void)e;
  return 0;
}
static int __ftl_fma_check(void) { return __ftl_fma_hw = 2; }
int __builtin_cpu_supports(const char* f) {
  static const char* const rva23[] = {"zba", "zbb", "zbs", "zcb", "zfa", "zicond", "zihintpause", "zicbop", 0};
  if (f[0] >= 'a' && f[0] <= 'z' && !f[1]) return (int)(__ftl_auxval(16) >> (f[0] - 'a') & 1);
  for (int i = 0; rva23[i]; i++)
    if (!strcmp(rva23[i], f)) return 1;
  return 0;
}
int __builtin_cpu_is(const char* name) { return 0; }
