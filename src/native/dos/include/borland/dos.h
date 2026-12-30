/* <dos.h>. FP_SEG, FP_OFF and MK_FP are macros on segment arithmetic in
 * Borland's header; here they are routines, so that the tool emits
 * dos_FP_SEG, dos_FP_OFF and dos_MK_FP and lists every use. enable and
 * disable are the instructions STI and CLI there. The pseudo-registers
 * are declared so that the tool can name them where it rejects them. */
#ifndef DOS_LOWER_DOS_H
#define DOS_LOWER_DOS_H
#include "_lower.h"

struct WORDREGS {
    unsigned int ax, bx, cx, dx, si, di, cflag, flags;
};
struct BYTEREGS {
    unsigned char al, ah, bl, bh, cl, ch, dl, dh;
};
union REGS {
    struct WORDREGS x;
    struct BYTEREGS h;
};
struct SREGS {
    unsigned int es;
    unsigned int cs;
    unsigned int ss;
    unsigned int ds;
};
struct dfree {
    unsigned df_avail;
    unsigned df_total;
    unsigned df_bsec;
    unsigned df_sclus;
};

extern unsigned _psp;

unsigned FP_SEG(const void far *fp);
unsigned FP_OFF(const void far *fp);
void far *MK_FP(unsigned seg, unsigned ofs);

void delay(unsigned milliseconds);
void disable(void);
void enable(void);
void getdfree(unsigned char drive, struct dfree far *dtable);
/* Borland's own header leaves the parameters of the three handlers open,
 * "()"; they are written out here so that the generated prototypes are those
 * of the handwritten library (dos_rtl.h) and hold in C23 as well. */
void interrupt (far *getvect(int interruptno))(void);
void harderr(int (*handler)(int error, int ax, int bp, int si));
void hardretn(int retn);
int int86(int intno, union REGS far *inregs, union REGS far *outregs);
int int86x(int intno, union REGS far *inregs, union REGS far *outregs,
           struct SREGS far *segregs);
int intdos(union REGS far *inregs, union REGS far *outregs);
void keep(unsigned char status, unsigned size);
void nosound(void);
int peek(unsigned segment, unsigned offset);
char peekb(unsigned segment, unsigned offset);
void poke(unsigned segment, unsigned offset, int value);
void pokeb(unsigned segment, unsigned offset, char value);
unsigned char inportb(unsigned portid);
unsigned inport(unsigned portid);
void outportb(unsigned portid, unsigned char value);
void outport(unsigned portid, unsigned value);
void setvect(int interruptno, void interrupt (far *isr)(void));
void sound(unsigned frequency);

int far _OvrInitEms(unsigned emsHandle, unsigned emsFirst, unsigned emsPages);
int far _OvrInitExt(unsigned long extStart, unsigned long extLength);

#endif
