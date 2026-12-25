/* Our own start-up program for the sound processor, the 64 bytes at $FFC0-$FFFF (spec §5.5). The console's own
 * program is copyrighted, so this one was written anew from the documented behaviour (fullsnes, "SNES APU Main CPU
 * Communication Port"; the SNESdev wiki, "S-SMP", the boot protocol): stack at $EF, the zero page $00-$EF cleared,
 * $AA / $BB in ports 0 / 1, the $CC start, the block transfer with the echoed counter, a non-zero port 1 meaning
 * "a block follows" and zero meaning "jump to the address in ports 2 / 3", and the reset vector $FFC0. Games jump
 * back to $FFC0 for another upload. Hand-assembled; each line is one instruction. */
#include "snes_internal.h"

const uint8_t snes_ipl[64] = {
    0xCD, 0xEF,       /* FFC0       MOV X,#$EF                                                  */
    0xBD,             /* FFC2       MOV SP,X          the stack at $01EF                        */
    0xE8, 0x00,       /* FFC3       MOV A,#0                                                    */
    0xC6,             /* FFC5 clr:  MOV (X),A         $EF down to $01                           */
    0x1D,             /* FFC6       DEC X                                                       */
    0xD0, 0xFC,       /* FFC7       BNE clr                                                     */
    0xC6,             /* FFC9       MOV (X),A         and $00                                   */
    0x8F, 0xAA, 0xF4, /* FFCA       MOV $F4,#$AA      ready: $AA / $BB in ports 0 / 1           */
    0x8F, 0xBB, 0xF5, /* FFCD       MOV $F5,#$BB                                                */
    0x78, 0xCC, 0xF4, /* FFD0 go:   CMP $F4,#$CC      the CPU starts with $CC in port 0         */
    0xD0, 0xFB,       /* FFD3       BNE go                                                      */
    0xBA, 0xF6,       /* FFD5 cmd:  MOVW YA,$F6       the address from ports 2 / 3 ...          */
    0xDA, 0x00,       /* FFD7       MOVW $00,YA       ... kept at $00 / $01                     */
    0xEB, 0xF4,       /* FFD9       MOV Y,$F4         the command's counter                     */
    0xE4, 0xF5,       /* FFDB       MOV A,$F5         port 1: 0 = jump, else a block follows    */
    0xCB, 0xF4,       /* FFDD       MOV $F4,Y         echo the counter                          */
    0xF0, 0x19,       /* FFDF       BEQ jump                                                    */
    0xEB, 0xF4,       /* FFE1 w0:   MOV Y,$F4         a block: wait for port 0 to drop to 0 (the    */
    0xD0, 0xFC,       /* FFE3       BNE w0            first byte; port 1 may already hold it)     */
    0x7E, 0xF4,       /* FFE5 wait: CMP Y,$F4         port 0 = the index of the byte in port 1  */
    0xD0, 0x0D,       /* FFE7       BNE other                                                   */
    0xE4, 0xF5,       /* FFE9       MOV A,$F5                                                   */
    0xCB, 0xF4,       /* FFEB       MOV $F4,Y         echo the index                            */
    0xD7, 0x00,       /* FFED       MOV [$00]+Y,A                                               */
    0xFC,             /* FFEF       INC Y                                                       */
    0xD0, 0xF3,       /* FFF0       BNE wait                                                    */
    0xAB, 0x01,       /* FFF2       INC $01           the next 256 bytes                        */
    0x2F, 0xEF,       /* FFF4       BRA wait                                                    */
    0x30, 0xDD,       /* FFF6 other: BMI cmd          port 0 ahead of Y: a new command          */
    0x2F, 0xEB,       /* FFF8       BRA wait          else the byte has not come yet            */
    0x5D,             /* FFFA jump: MOV X,A           X = 0                                     */
    0x1F, 0x00, 0x00, /* FFFB       JMP [!$0000+X]                                              */
    0xC0, 0xFF,       /* FFFE       the reset vector: $FFC0                                     */
};
