/* Compiler/libc helpers needed by the freestanding QuickJS build. */
#include <stdint.h>
#include <stdlib.h>
unsigned __int128 __udivti3(unsigned __int128 numerator,unsigned __int128 denominator){
    if(!denominator)abort();
    unsigned __int128 quotient=0,remainder=0;
    for(int bit=127;bit>=0;bit--){
        int carry=(int)(remainder>>127);
        remainder=(remainder<<1)|((numerator>>bit)&1);
        if(carry||remainder>=denominator){remainder-=denominator;quotient|=(unsigned __int128)1<<bit;}
    }
    return quotient;
}
long lrint(double value){long result;__asm__("cvtsd2si %1, %0":"=r"(result):"x"(value));return result;}
