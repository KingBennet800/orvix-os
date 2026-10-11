#ifndef _ORVIX_SETJMP_H
#define _ORVIX_SETJMP_H
/* ebx esi edi ebp esp eip - callee-saved plus the return frame. */
typedef unsigned long jmp_buf[6];
int  setjmp(jmp_buf env);
__attribute__((noreturn)) void longjmp(jmp_buf env, int val);
#endif
