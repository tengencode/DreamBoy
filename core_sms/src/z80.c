/* The Z80, a whole instruction at a time. Opcode decoding by the x / y / z fields ("Decoding Z80 Opcodes", Cristian
 * Dinu); flags, the undocumented X / Y bits, MEMPTR (WZ) and T-states from "The Undocumented Z80 Documented" (Sean
 * Young) and the MEMPTR notes it cites. */
#include "sms_internal.h"

enum { C_ = SMS_FLAG_C, N_ = SMS_FLAG_N, PV_ = SMS_FLAG_PV, X_ = SMS_FLAG_X, H_ = SMS_FLAG_H, Y_ = SMS_FLAG_Y,
       Z_ = SMS_FLAG_Z, S_ = SMS_FLAG_S, XY_ = SMS_FLAG_X | SMS_FLAG_Y };

static inline uint8_t get_a(const sms_z80_t *c) { return (uint8_t)(c->af >> 8); }
static inline uint8_t get_f(const sms_z80_t *c) { return (uint8_t)c->af; }
static inline void set_a(sms_z80_t *c, unsigned v) { c->af = (uint16_t)((v & 0xFF) << 8 | (c->af & 0xFF)); }
static inline void set_f(sms_z80_t *c, unsigned v) { c->af = (uint16_t)((c->af & 0xFF00) | (v & 0xFF)); }
static inline uint8_t hi(uint16_t v) { return (uint8_t)(v >> 8); }
static inline uint8_t lo(uint16_t v) { return (uint8_t)v; }
static inline void set_hi(uint16_t *r, unsigned v) { *r = (uint16_t)((v & 0xFF) << 8 | (*r & 0xFF)); }
static inline void set_lo(uint16_t *r, unsigned v) { *r = (uint16_t)((*r & 0xFF00) | (v & 0xFF)); }

/* S, Z and the X / Y bits of a result; with P/V as its parity. */
static inline uint8_t sz53(unsigned v) {
    v &= 0xFF;
    return (uint8_t)((v & (S_ | XY_)) | (v ? 0 : Z_));
}
static inline uint8_t szp(unsigned v) {
    v &= 0xFF;
    return (uint8_t)(sz53(v) | (__builtin_parity(v) ? 0 : PV_));
}

static inline void inc_r(sms_z80_t *c) { c->r = (uint8_t)((c->r & 0x80) | ((c->r + 1) & 0x7F)); }

static inline uint8_t rd(sms_t *s, uint16_t a) { return sms_mem_read(s, a); }
static inline void wr(sms_t *s, uint16_t a, uint8_t v) { sms_mem_write(s, a, v); }
static inline uint16_t rd16(sms_t *s, uint16_t a) { return (uint16_t)(rd(s, a) | rd(s, (uint16_t)(a + 1)) << 8); }
static inline void wr16(sms_t *s, uint16_t a, uint16_t v) {
    wr(s, a, lo(v));
    wr(s, (uint16_t)(a + 1), hi(v));
}
static inline uint8_t fetch(sms_t *s) { return rd(s, s->z80.pc++); }
static inline uint16_t fetch16(sms_t *s) {
    uint16_t v = rd16(s, s->z80.pc);
    s->z80.pc += 2;
    return v;
}
static inline void push(sms_t *s, uint16_t v) {
    s->z80.sp -= 2;
    wr(s, (uint16_t)(s->z80.sp + 1), hi(v));
    wr(s, s->z80.sp, lo(v));
}
static inline uint16_t pop(sms_t *s) {
    uint16_t v = rd16(s, s->z80.sp);
    s->z80.sp += 2;
    return v;
}

/* A port access at T-state `at` of the running instruction (s->cycles is the instruction's start meanwhile). */
static uint8_t io_in(sms_t *s, uint8_t port, int at) {
    uint64_t start = s->cycles;
    s->cycles += (uint64_t)at;
    uint8_t v = sms_port_in(s, port);
    s->cycles = start;
    return v;
}
static void io_out(sms_t *s, uint8_t port, uint8_t v, int at) {
    uint64_t start = s->cycles;
    s->cycles += (uint64_t)at;
    sms_port_out(s, port, v);
    s->cycles = start;
}

/* The 8-bit registers by their opcode number: B C D E H L (HL) A. xy is HL, IX or IY: its halves stand for H / L. */
static uint8_t get_r(const sms_z80_t *c, int i, const uint16_t *xy) {
    switch (i) {
    case 0: return hi(c->bc);
    case 1: return lo(c->bc);
    case 2: return hi(c->de);
    case 3: return lo(c->de);
    case 4: return hi(*xy);
    case 5: return lo(*xy);
    default: return get_a(c);
    }
}
static void set_r(sms_z80_t *c, int i, uint16_t *xy, uint8_t v) {
    switch (i) {
    case 0: set_hi(&c->bc, v); break;
    case 1: set_lo(&c->bc, v); break;
    case 2: set_hi(&c->de, v); break;
    case 3: set_lo(&c->de, v); break;
    case 4: set_hi(xy, v); break;
    case 5: set_lo(xy, v); break;
    default: set_a(c, v); break;
    }
}
static uint16_t *rp(sms_z80_t *c, int p, uint16_t *xy) { /* BC DE HL SP */
    return p == 0 ? &c->bc : p == 1 ? &c->de : p == 2 ? xy : &c->sp;
}
static uint16_t *rp2(sms_z80_t *c, int p, uint16_t *xy) { /* BC DE HL AF */
    return p == 3 ? &c->af : rp(c, p, xy);
}
static bool cond(uint8_t f, int y) { /* NZ Z NC C PO PE P M */
    static const uint8_t mask[4] = {Z_, C_, PV_, S_};
    bool set = (f & mask[y >> 1]) != 0;
    return (y & 1) ? set : !set;
}

/* ADD ADC SUB SBC AND XOR OR CP; CP takes X / Y from the operand. */
static void alu(sms_z80_t *c, int op, uint8_t v) {
    unsigned a = get_a(c), cin = get_f(c) & C_, r, f;
    switch (op) {
    case 0: case 1:
        r = a + v + (op == 1 ? cin : 0);
        f = sz53(r) | ((a ^ v ^ r) & H_) | (((a ^ r) & (v ^ r) & 0x80) >> 5) | (r >> 8 & C_);
        set_a(c, r);
        break;
    case 2: case 3: case 7:
        r = a - v - (op == 3 ? cin : 0);
        f = sz53(r) | ((a ^ v ^ r) & H_) | (((a ^ v) & (a ^ r) & 0x80) >> 5) | N_ | (r >> 8 & C_);
        if (op == 7) f = (f & ~(unsigned)XY_) | (v & XY_);
        else set_a(c, r);
        break;
    case 4: r = a & v, f = szp(r) | H_, set_a(c, r); break;
    case 5: r = a ^ v, f = szp(r), set_a(c, r); break;
    default: r = a | v, f = szp(r), set_a(c, r); break;
    }
    set_f(c, f);
}

static uint8_t inc8(sms_z80_t *c, uint8_t v) {
    uint8_t r = (uint8_t)(v + 1);
    set_f(c, (get_f(c) & C_) | sz53(r) | ((r & 0x0F) == 0 ? H_ : 0) | (v == 0x7F ? PV_ : 0));
    return r;
}
static uint8_t dec8(sms_z80_t *c, uint8_t v) {
    uint8_t r = (uint8_t)(v - 1);
    set_f(c, (get_f(c) & C_) | N_ | sz53(r) | ((v & 0x0F) == 0 ? H_ : 0) | (v == 0x80 ? PV_ : 0));
    return r;
}

static void add16(sms_z80_t *c, uint16_t *d, uint16_t v) {
    uint32_t r = (uint32_t)*d + v;
    c->wz = (uint16_t)(*d + 1);
    set_f(c, (get_f(c) & (S_ | Z_ | PV_)) | ((r >> 8) & XY_) | (((*d ^ v ^ r) >> 8) & H_) | (r >> 16 & C_));
    *d = (uint16_t)r;
}
static void adc_sbc16(sms_z80_t *c, uint16_t v, bool sub) {
    uint32_t h = c->hl, cin = get_f(c) & C_;
    uint32_t r = sub ? h - v - cin : h + v + cin;
    uint32_t ov = sub ? (h ^ v) & (h ^ r) & 0x8000 : ~(h ^ v) & (h ^ r) & 0x8000;
    c->wz = (uint16_t)(h + 1);
    set_f(c, ((r >> 8) & (S_ | XY_)) | ((r & 0xFFFF) ? 0 : Z_) | (((h ^ v ^ r) >> 8) & H_) | (ov >> 13) |
                 (sub ? N_ : 0) | (r >> 16 & C_));
    c->hl = (uint16_t)r;
}

/* The CB rotates and shifts: RLC RRC RL RR SLA SRA SLL SRL. */
static uint8_t rot(sms_z80_t *c, int y, uint8_t v) {
    unsigned cf = get_f(c) & C_, out, r;
    switch (y) {
    case 0: out = v >> 7, r = (unsigned)v << 1 | out; break;
    case 1: out = v & 1, r = v >> 1 | out << 7; break;
    case 2: out = v >> 7, r = (unsigned)v << 1 | cf; break;
    case 3: out = v & 1, r = v >> 1 | cf << 7; break;
    case 4: out = v >> 7, r = (unsigned)v << 1; break;
    case 5: out = v & 1, r = v >> 1 | (v & 0x80); break;
    case 6: out = v >> 7, r = (unsigned)v << 1 | 1; break;
    default: out = v & 1, r = v >> 1; break;
    }
    set_f(c, szp(r) | out);
    return (uint8_t)r;
}

/* RLCA RRCA RLA RRA DAA CPL SCF CCF */
static void acc_op(sms_z80_t *c, int y) {
    unsigned a = get_a(c), f = get_f(c), keep = f & (S_ | Z_ | PV_), r;
    switch (y) {
    case 0: r = (a << 1 | a >> 7) & 0xFF, set_f(c, keep | (r & (XY_ | C_))); break;
    case 1: r = (a >> 1 | a << 7) & 0xFF, set_f(c, keep | (r & XY_) | (a & 1)); break;
    case 2: r = (a << 1 | (f & C_)) & 0xFF, set_f(c, keep | (r & XY_) | a >> 7); break;
    case 3: r = a >> 1 | (f & C_) << 7, set_f(c, keep | (r & XY_) | (a & 1)); break;
    case 4: {
        unsigned diff = 0, cf = f & C_, h;
        if ((f & H_) || (a & 0x0F) > 9) diff |= 0x06;
        if (cf || a > 0x99) diff |= 0x60, cf = 1;
        h = (f & N_) ? ((f & H_) && (a & 0x0F) < 6) : (a & 0x0F) > 9;
        r = ((f & N_) ? a - diff : a + diff) & 0xFF;
        set_f(c, szp(r) | (h ? H_ : 0) | (f & N_) | cf);
        break;
    }
    case 5: r = ~a & 0xFF, set_f(c, (f & (S_ | Z_ | PV_ | C_)) | H_ | N_ | (r & XY_)); break;
    case 6: r = a, set_f(c, keep | C_ | (a & XY_)); break; /* SCF / CCF: X / Y from A */
    default: r = a, set_f(c, keep | ((f & C_) ? H_ : C_) | (a & XY_)); break;
    }
    set_a(c, r);
}

static int exec_cb(sms_t *s) {
    sms_z80_t *c = &s->z80;
    uint8_t op = fetch(s);
    inc_r(c);
    int x = op >> 6, y = op >> 3 & 7, z = op & 7;
    uint8_t v = z == 6 ? rd(s, c->hl) : get_r(c, z, &c->hl), r;
    switch (x) {
    case 0: r = rot(c, y, v); break;
    case 1: /* BIT: X / Y from the register, or for (HL) from WZ's high byte */
        set_f(c, (get_f(c) & C_) | H_ | ((v >> y & 1) ? (y == 7 ? S_ : 0) : (Z_ | PV_)) |
                     ((z == 6 ? hi(c->wz) : v) & XY_));
        return z == 6 ? 12 : 8;
    case 2: r = (uint8_t)(v & ~(1u << y)); break;
    default: r = (uint8_t)(v | 1u << y); break;
    }
    if (z == 6) wr(s, c->hl, r);
    else set_r(c, z, &c->hl, r);
    return z == 6 ? 15 : 8;
}

/* The block instructions: LDI CPI INI OUTI (y = 4), the D forms (5), the repeating ones (6, 7). */
static int block(sms_t *s, int y, int z) {
    sms_z80_t *c = &s->z80;
    int dir = (y & 1) ? -1 : 1;
    bool rep = y >= 6, again;
    uint8_t a = get_a(c), f = get_f(c), v;
    switch (z) {
    case 0: { /* LDI: X / Y from A + the byte (bits 3 and 1) */
        v = rd(s, c->hl);
        wr(s, c->de, v);
        c->hl = (uint16_t)(c->hl + dir), c->de = (uint16_t)(c->de + dir), c->bc--;
        unsigned n = a + v;
        set_f(c, (f & (S_ | Z_ | C_)) | (c->bc ? PV_ : 0) | (n & X_) | ((n << 4) & Y_));
        again = rep && c->bc;
        break;
    }
    case 1: { /* CPI: X / Y from A - byte - H */
        v = rd(s, c->hl);
        unsigned r = (a - v) & 0xFF, h = (a ^ v ^ r) & H_, n = r - (h ? 1 : 0);
        c->hl = (uint16_t)(c->hl + dir), c->bc--, c->wz = (uint16_t)(c->wz + dir);
        set_f(c, (f & C_) | N_ | (r & S_) | (r ? 0 : Z_) | h | (c->bc ? PV_ : 0) | (n & X_) | ((n << 4) & Y_));
        again = rep && c->bc && r;
        break;
    }
    case 2: { /* INI: the port read with B before the decrement */
        c->wz = (uint16_t)(c->bc + dir);
        v = io_in(s, lo(c->bc), 13);
        wr(s, c->hl, v);
        set_hi(&c->bc, hi(c->bc) - 1);
        c->hl = (uint16_t)(c->hl + dir);
        unsigned k = v + ((lo(c->bc) + dir) & 0xFF), b = hi(c->bc);
        set_f(c, sz53(b) | ((v & 0x80) ? N_ : 0) | (k > 255 ? H_ | C_ : 0) | (__builtin_parity((k & 7) ^ b) ? 0 : PV_));
        again = rep && b;
        break;
    }
    default: { /* OUTI: B decremented before the port write */
        v = rd(s, c->hl);
        set_hi(&c->bc, hi(c->bc) - 1);
        c->wz = (uint16_t)(c->bc + dir);
        io_out(s, lo(c->bc), v, 16);
        c->hl = (uint16_t)(c->hl + dir);
        unsigned k = v + lo(c->hl), b = hi(c->bc);
        set_f(c, sz53(b) | ((v & 0x80) ? N_ : 0) | (k > 255 ? H_ | C_ : 0) | (__builtin_parity((k & 7) ^ b) ? 0 : PV_));
        again = rep && b;
        break;
    }
    }
    if (!again) return 16;
    c->pc -= 2;
    if (z <= 1) c->wz = (uint16_t)(c->pc + 1);
    return 21;
}

static int exec_ed(sms_t *s) {
    sms_z80_t *c = &s->z80;
    uint8_t op = fetch(s);
    inc_r(c);
    int x = op >> 6, y = op >> 3 & 7, z = op & 7, p = y >> 1, q = y & 1;
    if (x == 2) return z <= 3 && y >= 4 ? block(s, y, z) : 8;
    if (x != 1) return 8; /* the holes: an 8-T-state NOP */
    switch (z) {
    case 0: { /* IN r,(C); y = 6: flags only */
        uint8_t v = io_in(s, lo(c->bc), 12);
        c->wz = (uint16_t)(c->bc + 1);
        set_f(c, (get_f(c) & C_) | szp(v));
        if (y != 6) set_r(c, y, &c->hl, v);
        return 12;
    }
    case 1: /* OUT (C),r; y = 6: OUT (C),0 */
        io_out(s, lo(c->bc), y == 6 ? 0 : get_r(c, y, &c->hl), 12);
        c->wz = (uint16_t)(c->bc + 1);
        return 12;
    case 2: adc_sbc16(c, *rp(c, p, &c->hl), !q); return 15;
    case 3: {
        uint16_t nn = fetch16(s);
        if (q) *rp(c, p, &c->hl) = rd16(s, nn);
        else wr16(s, nn, *rp(c, p, &c->hl));
        c->wz = (uint16_t)(nn + 1);
        return 20;
    }
    case 4: { /* NEG */
        uint8_t v = get_a(c);
        set_a(c, 0);
        alu(c, 2, v);
        return 8;
    }
    case 5: /* RETN / RETI */
        c->pc = c->wz = pop(s);
        c->iff1 = c->iff2;
        return 14;
    case 6: c->im = (uint8_t)((y & 3) < 2 ? 0 : (y & 3) - 1); return 8;
    default:
        switch (y) {
        case 0: c->i = get_a(c); return 9;
        case 1: c->r = get_a(c); return 9;
        case 2: case 3: {
            uint8_t v = y == 2 ? c->i : c->r;
            set_a(c, v);
            set_f(c, (get_f(c) & C_) | sz53(v) | (c->iff2 ? PV_ : 0));
            return 9;
        }
        case 4: case 5: { /* RRD / RLD */
            uint8_t m = rd(s, c->hl), a = get_a(c), na;
            if (y == 4) wr(s, c->hl, (uint8_t)(a << 4 | m >> 4)), na = (uint8_t)((a & 0xF0) | (m & 0x0F));
            else wr(s, c->hl, (uint8_t)(m << 4 | (a & 0x0F))), na = (uint8_t)((a & 0xF0) | m >> 4);
            set_a(c, na);
            set_f(c, (get_f(c) & C_) | szp(na));
            c->wz = (uint16_t)(c->hl + 1);
            return 18;
        }
        default: return 8;
        }
    }
}

/* The memory operand of an (HL) form: (HL), or with a prefix (IX+d) / (IY+d), its displacement fetched here. */
static uint16_t mem_at(sms_t *s, uint16_t *xy) {
    sms_z80_t *c = &s->z80;
    if (xy == &c->hl) return c->hl;
    return c->wz = (uint16_t)(*xy + (int8_t)fetch(s));
}

static int exec_index(sms_t *s, uint16_t *xy);

/* One opcode (already fetched). xy is HL, or IX / IY after a prefix: it stands for HL and its halves for H / L,
 * except next to an (IX+d) operand, where H and L are the real ones. */
static int exec(sms_t *s, uint8_t op, uint16_t *xy) {
    sms_z80_t *c = &s->z80;
    int x = op >> 6, y = op >> 3 & 7, z = op & 7, p = y >> 1, q = y & 1;
    switch (x) {
    case 1:
        if (op == 0x76) { /* HALT */
            c->halted = true;
            return 4;
        }
        if (z == 6) return set_r(c, y, &c->hl, rd(s, mem_at(s, xy))), 7;
        if (y == 6) return wr(s, mem_at(s, xy), get_r(c, z, &c->hl)), 7;
        set_r(c, y, xy, get_r(c, z, xy));
        return 4;
    case 2:
        alu(c, y, z == 6 ? rd(s, mem_at(s, xy)) : get_r(c, z, xy));
        return z == 6 ? 7 : 4;
    case 0:
        switch (z) {
        case 0:
            if (y == 0) return 4;
            if (y == 1) {
                uint16_t t = c->af;
                c->af = c->af2, c->af2 = t;
                return 4;
            }
            {
                int8_t d = (int8_t)fetch(s);
                bool jump;
                if (y == 2) set_hi(&c->bc, hi(c->bc) - 1), jump = hi(c->bc) != 0;
                else jump = y == 3 || cond(get_f(c), y - 4);
                if (!jump) return y == 2 ? 8 : 7;
                c->pc = c->wz = (uint16_t)(c->pc + d);
                return y == 2 ? 13 : 12;
            }
        case 1:
            if (!q) return *rp(c, p, xy) = fetch16(s), 10;
            add16(c, xy, *rp(c, p, xy));
            return 11;
        case 2: {
            uint8_t a = get_a(c);
            switch (y) {
            case 0: case 2:
                wr(s, *rp(c, p, xy), a);
                c->wz = (uint16_t)(a << 8 | ((*rp(c, p, xy) + 1) & 0xFF));
                return 7;
            case 1: case 3:
                c->wz = (uint16_t)(*rp(c, p, xy) + 1);
                set_a(c, rd(s, *rp(c, p, xy)));
                return 7;
            case 4: case 5: {
                uint16_t nn = fetch16(s);
                if (q) *xy = rd16(s, nn);
                else wr16(s, nn, *xy);
                c->wz = (uint16_t)(nn + 1);
                return 16;
            }
            default: {
                uint16_t nn = fetch16(s);
                if (q) set_a(c, rd(s, nn)), c->wz = (uint16_t)(nn + 1);
                else wr(s, nn, a), c->wz = (uint16_t)(a << 8 | ((nn + 1) & 0xFF));
                return 13;
            }
            }
        }
        case 3: {
            uint16_t *r = rp(c, p, xy);
            *r = (uint16_t)(q ? *r - 1 : *r + 1);
            return 6;
        }
        case 4: case 5:
            if (y == 6) {
                uint16_t a = mem_at(s, xy);
                uint8_t v = rd(s, a);
                wr(s, a, z == 4 ? inc8(c, v) : dec8(c, v));
                return 11;
            }
            set_r(c, y, xy, z == 4 ? inc8(c, get_r(c, y, xy)) : dec8(c, get_r(c, y, xy)));
            return 4;
        case 6: {
            if (y == 6) { /* LD (IX+d),n: the displacement comes before n */
                uint16_t a = mem_at(s, xy);
                return wr(s, a, fetch(s)), 10;
            }
            uint8_t n = fetch(s);
            set_r(c, y, xy, n);
            return 7;
        }
        default: acc_op(c, y); return 4;
        }
    default: /* x = 3 */
        switch (z) {
        case 0:
            if (!cond(get_f(c), y)) return 5;
            c->pc = c->wz = pop(s);
            return 11;
        case 1:
            if (!q) return *rp2(c, p, xy) = pop(s), 10;
            switch (p) {
            case 0: c->pc = c->wz = pop(s); return 10;
            case 1: {
                uint16_t t;
                t = c->bc, c->bc = c->bc2, c->bc2 = t;
                t = c->de, c->de = c->de2, c->de2 = t;
                t = c->hl, c->hl = c->hl2, c->hl2 = t;
                return 4;
            }
            case 2: c->pc = *xy; return 4;
            default: c->sp = *xy; return 6;
            }
        case 2: {
            uint16_t nn = fetch16(s);
            c->wz = nn;
            if (cond(get_f(c), y)) c->pc = nn;
            return 10;
        }
        case 3:
            switch (y) {
            case 0: c->pc = c->wz = fetch16(s); return 10;
            case 1: return exec_cb(s); /* (a prefix before CB goes to exec_xycb) */
            case 2: {
                uint8_t n = fetch(s), a = get_a(c);
                c->wz = (uint16_t)(a << 8 | ((n + 1) & 0xFF));
                io_out(s, n, a, 11);
                return 11;
            }
            case 3: {
                uint8_t n = fetch(s);
                c->wz = (uint16_t)((get_a(c) << 8 | n) + 1);
                set_a(c, io_in(s, n, 11));
                return 11;
            }
            case 4: {
                uint16_t v = rd16(s, c->sp);
                wr16(s, c->sp, *xy);
                *xy = c->wz = v;
                return 19;
            }
            case 5: {
                uint16_t t = c->de;
                c->de = c->hl, c->hl = t;
                return 4;
            }
            case 6: c->iff1 = c->iff2 = false; return 4;
            default: c->iff1 = c->iff2 = true, c->ei_delay = true; return 4;
            }
        case 4: {
            uint16_t nn = fetch16(s);
            c->wz = nn;
            if (!cond(get_f(c), y)) return 10;
            push(s, c->pc);
            c->pc = nn;
            return 17;
        }
        case 5:
            if (!q) return push(s, *rp2(c, p, xy)), 11;
            if (p == 0) {
                uint16_t nn = fetch16(s);
                c->wz = nn;
                push(s, c->pc);
                c->pc = nn;
                return 17;
            }
            if (p == 2) return exec_ed(s);
            return exec_index(s, p == 1 ? &c->ix : &c->iy);
        case 6: alu(c, y, fetch(s)); return 7;
        default:
            push(s, c->pc);
            c->pc = c->wz = (uint16_t)(y * 8);
            return 11;
        }
    }
}

/* DDCB d op / FDCB d op: the (IX+d) form of the CB table; neither d nor op counts as an opcode fetch. The result
 * also goes into the register the low 3 bits name (the real one, H and L included), unless they say (HL). */
static int exec_xycb(sms_t *s, uint16_t *xy) {
    sms_z80_t *c = &s->z80;
    uint16_t a = c->wz = (uint16_t)(*xy + (int8_t)fetch(s));
    uint8_t op = fetch(s), v = rd(s, a), r;
    int x = op >> 6, y = op >> 3 & 7, z = op & 7;
    switch (x) {
    case 0: r = rot(c, y, v); break;
    case 1:
        set_f(c, (get_f(c) & C_) | H_ | ((v >> y & 1) ? (y == 7 ? S_ : 0) : (Z_ | PV_)) | (hi(a) & XY_));
        return 20;
    case 2: r = (uint8_t)(v & ~(1u << y)); break;
    default: r = (uint8_t)(v | 1u << y); break;
    }
    wr(s, a, r);
    if (z != 6) set_r(c, z, &c->hl, r);
    return 23;
}

/* After a DD / FD prefix. A prefix followed by another counts for nothing: it is a 4-T-state step of its own, and
 * no interrupt comes before the next step (a run of prefixes through all memory still lets the frame end). Before ED
 * the prefix is a 4-T-state NOP. The (IX+d) forms take 8 T-states more than the (HL) ones (LD (IX+d),n: 5), the rest
 * 4. */
static int exec_index(sms_t *s, uint16_t *xy) {
    sms_z80_t *c = &s->z80;
    uint8_t op = sms_mem_peek(s, c->pc);
    if (op == 0xDD || op == 0xFD) {
        c->prefixed = true;
        return 4;
    }
    c->pc++;
    inc_r(c);
    if (op == 0xCB) return exec_xycb(s, xy);
    if (op == 0xED) return 4 + exec_ed(s);
    int x = op >> 6, y = op >> 3 & 7, z = op & 7;
    bool mem = op != 0x76 && ((x == 1 && (z == 6 || y == 6)) || (x == 2 && z == 6) ||
                              (x == 0 && y == 6 && z >= 4 && z <= 6));
    return 4 + (mem ? (op == 0x36 ? 5 : 8) : 0) + exec(s, op, xy);
}

void sms_z80_reset(sms_t *s) {
    s->z80 = (sms_z80_t){0};
    s->z80.sp = 0xDFF0; /* where the BIOS leaves the stack */
    s->z80.im = 1;
}

void sms_z80_irq(sms_t *s, int level) {
    s->z80.irq = level != 0;
}

void sms_z80_nmi(sms_t *s) {
    s->z80.nmi = true;
}

int sms_z80_step(sms_t *s) {
    sms_z80_t *c = &s->z80;
    int t;
    if (c->prefixed) { /* the instruction a prefix began: nothing comes between */
        c->prefixed = false;
        inc_r(c);
        t = exec(s, fetch(s), &c->hl);
    } else if (c->nmi) {
        c->nmi = c->halted = c->ei_delay = false;
        c->iff1 = false;
        inc_r(c);
        push(s, c->pc);
        c->pc = c->wz = 0x0066;
        t = 11;
    } else if (c->irq && c->iff1 && !c->ei_delay) {
        c->halted = false;
        c->iff1 = c->iff2 = false;
        inc_r(c);
        push(s, c->pc);
        if (c->im == 2) c->pc = rd16(s, (uint16_t)(c->i << 8 | 0xFF)), t = 19; /* the bus floats at $FF */
        else c->pc = 0x0038, t = 13; /* IM 0 reads $FF from the bus: RST $38 */
        c->wz = c->pc;
    } else {
        c->ei_delay = false;
        inc_r(c);
        t = c->halted ? 4 : exec(s, fetch(s), &c->hl);
    }
    s->cycles += (uint64_t)t;
    return t;
}
