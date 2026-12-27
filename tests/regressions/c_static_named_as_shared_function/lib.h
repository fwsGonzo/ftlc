#ifdef __cplusplus
extern "C" {
#endif
typedef struct Ctx Ctx;
Ctx* create(void);
int value(const Ctx* c);
#ifdef __cplusplus
}
#endif
