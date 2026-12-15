#pragma once
namespace mh {
inline constexpr const char* runtime = R"MHRT(
#define _DEFAULT_SOURCE 1
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <errno.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <sys/mman.h>
#endif
typedef int64_t I; typedef uint64_t U;
typedef __int128 X; typedef unsigned __int128 UX;
typedef double F; typedef struct { unsigned char dummy; } Unit;
#define UNIT ((Unit){0})
typedef struct { const unsigned char* p; I n; } S;
typedef struct Block { struct Block* next; size_t cap,used,total; max_align_t align; unsigned char data[]; } Block;
typedef struct Region { Block* head; } Region;
typedef struct Arr { Region* owner; I len,cap; size_t size; unsigned char* data; unsigned iter; } Arr;
typedef struct Cell { Region* owner; unsigned char* data; } Cell;
static _Noreturn void fail(const char* message){fprintf(stderr,"Method Hell: %s\n",message);exit(1);}
static _Noreturn void panic_s(S message){fputs("Method Hell: ",stderr);fwrite(message.p,1,(size_t)message.n,stderr);fputc('\n',stderr);exit(1);}
static void* os_alloc(size_t n){
#ifdef _WIN32
    void* p=VirtualAlloc(NULL,n,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!p)fail("allocation failed");return p;
#else
    void* p=mmap(NULL,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(p==MAP_FAILED)fail("allocation failed");return p;
#endif
}
static void os_free(void* p,size_t n){
#ifdef _WIN32
    (void)n;VirtualFree(p,0,MEM_RELEASE);
#else
    munmap(p,n);
#endif
}
static void drop(Region* r){while(r->head){Block* b=r->head;r->head=b->next;os_free(b,b->total);}}
static size_t bytes(I n,size_t size){if(n<0||(uint64_t)n>SIZE_MAX/(size?size:1))fail("allocation size");return (size_t)n*size;}
static void* alloc(Region* r,size_t n){
    const size_t a=_Alignof(max_align_t);
    if(n>SIZE_MAX-a)fail("allocation overflow");
    n=(n+a-1)&~(a-1);if(!n)n=a;
    Block* b=r->head;
    if(!b||n>b->cap-b->used){
        size_t cap=n>65536?n:65536;
        if(cap>SIZE_MAX-sizeof(Block))fail("allocation overflow");
        b=os_alloc(sizeof(Block)+cap);b->next=r->head;b->cap=cap;b->used=0;b->total=sizeof(Block)+cap;r->head=b;
    }
    void* out=b->data+b->used;b->used+=n;return out;
}
static I add_length(I a,I b){if(a<0||b<0||a>INT64_MAX-b)fail("length overflow");return a+b;}
static void index_check(I i,I n){if(i<0||i>=n)fail("index out of range");}
static void slice_check(I l,I h,I n){if(l<0||h<l||h>n)fail("slice out of range");}
static Arr* array_new(Region* r,size_t size,I capacity){
    if(capacity<0)fail("negative array length");
    Arr* a=alloc(r,sizeof(Arr));*a=(Arr){.owner=r,.size=size,.cap=capacity};
    if(capacity)a->data=alloc(r,bytes(capacity,size));return a;
}
static void iter_check(Arr* a){if(a->iter)fail("mutation during iteration");}
static void reserve_internal(Arr* a,I n){
    if(n<0)fail("negative capacity");
    if(n<=a->cap)return;
    I cap=a->cap>0?a->cap:4;
    while(cap<n){if(cap>INT64_MAX/2){cap=n;break;}cap*=2;}
    unsigned char* p=alloc(a->owner,bytes(cap,a->size));
    if(a->len)memcpy(p,a->data,bytes(a->len,a->size));a->data=p;a->cap=cap;
}
static void reserve_array(Arr* a,I n){iter_check(a);reserve_internal(a,n);}
static void push_raw(Arr* a,const void* value){iter_check(a);reserve_internal(a,add_length(a->len,1));memcpy(a->data+bytes(a->len,a->size),value,a->size);a->len++;}
static void array_get(Arr* a,I i,void* out){index_check(i,a->len);memcpy(out,a->data+bytes(i,a->size),a->size);}
static void array_set(Arr* a,I i,const void* v){index_check(i,a->len);memcpy(a->data+bytes(i,a->size),v,a->size);}
static void array_swap(Arr* a,I i,I j){index_check(i,a->len);index_check(j,a->len);unsigned char* p=a->data+bytes(i,a->size),*q=a->data+bytes(j,a->size);for(size_t k=0;k<a->size;k++){unsigned char c=p[k];p[k]=q[k];q[k]=c;}}
static Arr* array_slice(Region* r,Arr* a,I l,I h){slice_check(l,h,a->len);Arr* b=array_new(r,a->size,h-l);b->len=h-l;if(b->len)memcpy(b->data,a->data+bytes(l,a->size),bytes(b->len,a->size));return b;}
static Cell* cell_new(Region* r,size_t size,const void* v){Cell* c=alloc(r,sizeof(Cell));c->owner=r;c->data=alloc(r,size);memcpy(c->data,v,size);return c;}
static S str_lit(const char* s,I n){return (S){(const unsigned char*)s,n};}
#define LIT(s) str_lit(s,sizeof(s)-1)
static S str_copy(Region* r,S s){if(!s.n)return LIT("");unsigned char* p=alloc(r,bytes(s.n,1));memcpy(p,s.p,(size_t)s.n);return (S){p,s.n};}
static S str_slice(Region* r,S s,I l,I h){slice_check(l,h,s.n);return str_copy(r,(S){s.p+l,h-l});}
static int str_cmp(S a,S b){I n=a.n<b.n?a.n:b.n;int c=n?memcmp(a.p,b.p,(size_t)n):0;return c?c:(a.n>b.n)-(a.n<b.n);}
static S concat(Region* r,S a,S b){I n=add_length(a.n,b.n);unsigned char* p=alloc(r,bytes(n,1));if(a.n)memcpy(p,a.p,(size_t)a.n);if(b.n)memcpy(p+a.n,b.p,(size_t)b.n);return (S){p,n};}
static void append_s(Arr* a,S s){if(!s.n)return;reserve_internal(a,add_length(a->len,s.n));memcpy(a->data+a->len,s.p,(size_t)s.n);a->len+=s.n;}
static S finish(Arr* a){return (S){a->data?a->data:(const unsigned char*)"",a->len};}
static S read_stdin(Region* r){Arr* a=array_new(r,1,0);unsigned char buf[65536];size_t n;while((n=fread(buf,1,sizeof(buf),stdin))){append_s(a,(S){buf,(I)n});}if(ferror(stdin))fail("input failed");return finish(a);}
static void write_s(S s){if(s.n&&fwrite(s.p,1,(size_t)s.n,stdout)!=(size_t)s.n)fail("output failed");}
static void newline(void){if(fputc('\n',stdout)==EOF)fail("output failed");}
static bool space(unsigned char c){return c==32||(c>=9&&c<=13);}
static S trim(S s){while(s.n&&space(*s.p)){s.p++;s.n--;}while(s.n&&space(s.p[s.n-1]))s.n--;return s;}
static bool parse_integer(S s,UX positive,UX negative,bool unsigned_only,UX* result){
    s=trim(s);if(!s.n)return false;I i=0;bool neg=false;
    if(s.p[i]=='+'||s.p[i]=='-'){neg=s.p[i++]=='-';}
    if(i==s.n||(neg&&unsigned_only))return false;
    UX limit=neg?negative:positive,v=0;
    for(;i<s.n;i++){unsigned d=(unsigned)(s.p[i]-'0');if(d>9||v>(limit-d)/10)return false;v=v*10+d;}
    *result=neg?(UX)0-v:v;return true;
}
static I ints_value(S s){UX v;if(!parse_integer(s,INT64_MAX,(UX)INT64_MAX+1,false,&v))fail("invalid Int");return (I)(U)v;}
static bool parse_float(Region* scratch,S s,double* out){
    s=trim(s);I i=0;if(!s.n)return false;if(s.p[i]=='+'||s.p[i]=='-')i++;
    I start=i;while(i<s.n&&s.p[i]>='0'&&s.p[i]<='9')i++;if(i==start)return false;
    if(i<s.n&&s.p[i]=='.'){i++;start=i;while(i<s.n&&s.p[i]>='0'&&s.p[i]<='9')i++;if(i==start)return false;}
    if(i<s.n&&(s.p[i]=='e'||s.p[i]=='E')){i++;if(i<s.n&&(s.p[i]=='+'||s.p[i]=='-'))i++;start=i;while(i<s.n&&s.p[i]>='0'&&s.p[i]<='9')i++;if(i==start)return false;}
    if(i!=s.n)return false;char* z=alloc(scratch,bytes(add_length(s.n,1),1));memcpy(z,s.p,(size_t)s.n);z[s.n]=0;char* end;*out=strtod(z,&end);return end==z+s.n&&isfinite(*out);
}
static Arr* tokens(Region* r,S s,bool integers){
    Arr* a=array_new(r,integers?sizeof(I):sizeof(S),0);
    for(I i=0;i<s.n;){while(i<s.n&&space(s.p[i]))i++;I begin=i;while(i<s.n&&!space(s.p[i]))i++;if(i>begin){S v={s.p+begin,i-begin};if(integers){I n=ints_value(v);push_raw(a,&n);}else{v=str_copy(r,v);push_raw(a,&v);}}}
    return a;
}
static Arr* split_string(Region* r,S s,S sep){
    if(!sep.n)fail("empty split delimiter");Arr* a=array_new(r,sizeof(S),0);I start=0,i=0;
    while(i<=s.n-sep.n){if(!memcmp(s.p+i,sep.p,(size_t)sep.n)){S v=str_slice(r,s,start,i);push_raw(a,&v);i+=sep.n;start=i;}else i++;}
    S v=str_slice(r,s,start,s.n);push_raw(a,&v);return a;
}
static S uint_text(Region* r,UX x,bool neg){char b[48];int p=48;do{b[--p]=(char)('0'+x%10);x/=10;}while(x);if(neg)b[--p]='-';return str_copy(r,str_lit(b+p,48-p));}
static S int_text(Region* r,X x){return uint_text(r,x<0?(UX)0-(UX)x:(UX)x,x<0);}
static S float_text(Region* r,F x){
    if(isnan(x))return LIT("NaN");if(isinf(x))return x<0?LIT("-Infinity"):LIT("Infinity");if(x==0)return signbit(x)?LIT("-0"):LIT("0");
    char b[64];for(int n=1;n<=17;n++){snprintf(b,sizeof(b),"%.*g",n,x);if(strtod(b,NULL)==x)break;}return str_copy(r,str_lit(b,(I)strlen(b)));
}
static I i_from(U v){I r;memcpy(&r,&v,sizeof(r));return r;}
static X x_from(UX v){X r;memcpy(&r,&v,sizeof(r));return r;}
#define XMIN (x_from((UX)1<<127))
static I i_div(I a,I b){if(!b||(a==INT64_MIN&&b==-1))fail("integer division");return a/b;}
static I i_mod(I a,I b){if(!b||(a==INT64_MIN&&b==-1))fail("integer remainder");return a%b;}
static U u_div(U a,U b){if(!b)fail("integer division");return a/b;}
static U u_mod(U a,U b){if(!b)fail("integer remainder");return a%b;}
static X x_div(X a,X b){if(!b||(a==XMIN&&b==-1))fail("integer division");return a/b;}
static X x_mod(X a,X b){if(!b||(a==XMIN&&b==-1))fail("integer remainder");return a%b;}
static I shift(I n,I w){if(n<0||n>=w)fail("invalid shift");return n;}
static I i_abs(I a){if(a==INT64_MIN)fail("integer absolute overflow");return a<0?-a:a;}
static X x_abs(X a){if(a==XMIN)fail("integer absolute overflow");return a<0?-a:a;}
static I i_shr(I a,I n){n=shift(n,64);U u=(U)a;return i_from(a<0&&n?((u>>n)|(~(U)0<<(64-n))):u>>n);}
static X x_shr(X a,I n){n=shift(n,128);UX u=(UX)a;return x_from(a<0&&n?((u>>n)|(~(UX)0<<(128-n))):u>>n);}
static I x_to_i(X v){if(v<INT64_MIN||v>INT64_MAX)fail("Int conversion");return (I)v;}
static U x_to_u(X v){if(v<0||(UX)v>UINT64_MAX)fail("UInt conversion");return (U)v;}
static I f_to_i(F v){if(!isfinite(v)||v< -0x1p63||v>=0x1p63)fail("Int conversion");return (I)v;}
static U f_to_u(F v){if(!isfinite(v)||v<=-1||v>=0x1p64)fail("UInt conversion");return (U)v;}
static X f_to_x(F v){if(!isfinite(v)||v< -0x1p127||v>=0x1p127)fail("Int128 conversion");return (X)v;}
static F f_min(F a,F b){if(isnan(a)||isnan(b))return NAN;if(a==0&&b==0)return signbit(a)||signbit(b)?-0.0:0.0;return a<b?a:b;}
static F f_max(F a,F b){if(isnan(a)||isnan(b))return NAN;if(a==0&&b==0)return signbit(a)&&signbit(b)?-0.0:0.0;return a>b?a:b;}
static bool float_less(F a,F b){return isnan(b)?!isnan(a):!isnan(a)&&a<b;}
static Arr* range_array(Region* r,I start,I end,bool inclusive){
    X diff=(X)end-start+(inclusive?1:0);if(diff<0)diff=0;if(diff>INT64_MAX)fail("range length");
    Arr* a=array_new(r,sizeof(I),(I)diff);a->len=(I)diff;
    for(I i=0;i<a->len;i++){I v=i_from((U)start+(U)i);memcpy(a->data+(size_t)i*sizeof(I),&v,sizeof(I));}
    return a;
}
static U gcd_u(U a,U b){while(b){U c=a%b;a=b;b=c;}return a;}
static U lcm_u(U a,U b,U max){if(!a||!b)return 0;UX p=(UX)(a/gcd_u(a,b))*b;if(p>max)fail("lcm overflow");return (U)p;}
static U nonnegative(I a){if(a<0)fail("negative number");return (U)a;}
static U powmod(U a,U e,U m){if(!m)fail("zero modulus");U x=1%m;a%=m;while(e){if(e&1)x=(U)((UX)x*a%m);a=(U)((UX)a*a%m);e>>=1;}return x;}
)MHRT";
}
