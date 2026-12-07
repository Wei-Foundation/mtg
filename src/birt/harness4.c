#include <stdio.h>
#include <string.h>
typedef unsigned long long u64; typedef unsigned int u32; typedef int i32; typedef long long i64;
typedef struct { u64 ab, ae, cur, cs; } Ctx;
extern void* bi_parse(Ctx*,const char*); extern void* bi_from_i64(Ctx*,i64);
extern void* bi_add(Ctx*,void*,void*); extern void* bi_sub(Ctx*,void*,void*); extern void* bi_mul(Ctx*,void*,void*);
extern void* bi_div(Ctx*,void*,void*); extern void* bi_mod(Ctx*,void*,void*);
extern char* bi_str(Ctx*,void*);
static char arena[16*1024*1024];
static Ctx ctx;
static int fails=0;
static void chk(const char* got,const char* want,const char* what){
  if(strcmp(got,want)==0) printf("OK   %s = %s\n",what,got);
  else { printf("FAIL %s = %s (want %s)\n",what,got,want); fails++; }
}
int main(void){
  memset(&ctx,0,sizeof(ctx));
  ctx.ab=(u64)(unsigned long long)arena; ctx.ae=ctx.ab+sizeof(arena);
  void* big=bi_parse(&ctx,"1606938044258990275541962092341162602522202993782792835301376"); /* 2^200 */
  void* big2=bi_mul(&ctx,big,big); /* 2^400 */
  chk(bi_str(&ctx,bi_div(&ctx,big2,big)),"1606938044258990275541962092341162602522202993782792835301376","2^400/2^200");
  chk(bi_str(&ctx,bi_mod(&ctx,big2,big)),"0","2^400%2^200");
  void* a=bi_from_i64(&ctx,17),*b=bi_from_i64(&ctx,5);
  chk(bi_str(&ctx,bi_div(&ctx,a,b)),"3","17/5");
  chk(bi_str(&ctx,bi_mod(&ctx,a,b)),"2","17%5");
  chk(bi_str(&ctx,bi_div(&ctx,b,a)),"0","5/17");
  chk(bi_str(&ctx,bi_mod(&ctx,b,a)),"5","5%17");
  void* na=bi_from_i64(&ctx,-17),*nb=bi_from_i64(&ctx,5);
  chk(bi_str(&ctx,bi_div(&ctx,na,nb)),"-3","-17/5");
  chk(bi_str(&ctx,bi_mod(&ctx,na,nb)),"-2","-17%5");
  chk(bi_str(&ctx,bi_div(&ctx,nb,na)),"0","5/-17");
  chk(bi_str(&ctx,bi_mod(&ctx,nb,na)),"5","5%-17");
  /* 100! / 99! == 100 */
  void* f=bi_from_i64(&ctx,1);
  for(int i=2;i<=100;i++) f=bi_mul(&ctx,f,bi_from_i64(&ctx,i));
  void* f99=bi_div(&ctx,f,bi_from_i64(&ctx,100));
  chk(bi_str(&ctx,bi_mul(&ctx,f99,bi_from_i64(&ctx,100))),bi_str(&ctx,f),"100!/100*100==100!");
  chk(bi_str(&ctx,bi_mod(&ctx,f,bi_from_i64(&ctx,7))),"0","100!%7");
  printf(fails? "FAILURES=%d\n":"ALL_OK=%d\n",fails);
  return fails;
}
