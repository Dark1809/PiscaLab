/* SPDX-License-Identifier: GPL-3.0-or-later
 * Runs random instructions and prints what they leave behind. The same program
 * runs in our simulator and in QEMU (tools/stm32/comparar-qemu.sh): the lines
 * must be equal. Linked at 0, for a Cortex-M3 with RAM at 0x20000000. */
#include <stdint.h>

#ifndef SEED
#define SEED 12345
#endif
static uint32_t seed;
static uint32_t rnd(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static void semihost(int what, const void *arg) {
    register int r0 __asm__("r0") = what;
    register const void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory", "cc");
}

struct { uint32_t r[13], flags; } in, out;
static uint32_t buffer[64];
static uint16_t code[24] __attribute__((aligned(4)));

__attribute__((naked, noinline)) static void run(void) {
    __asm__ volatile(
        "push {r4-r11, lr}\n"
        "ldr r0, =in\n ldr r1, [r0, #52]\n msr apsr_nzcvq, r1\n"
        "ldr lr, =code+1\n ldm r0, {r0-r12}\n bx lr\n"
        ".global after\n.thumb_func\nafter:\n"
        "push {r0-r12}\n mrs r1, apsr\n ldr r0, =out\n str r1, [r0, #52]\n"
        "mov r1, sp\n movs r2, #13\n"
        "1: ldr r3, [r1], #4\n str r3, [r0], #4\n subs r2, #1\n bne 1b\n"
        "add sp, #52\n pop {r4-r11, pc}\n");
}
extern void after(void);

static uint32_t value(void) {
    static const uint32_t odd[] = {0, 1, 0xFFFFFFFF, 0x80000000, 0x7FFFFFFF, 0xFF, 0x8000, 31, 32, 33};
    const uint32_t k = rnd();
    return k & 1 ? rnd() : k & 2 ? odd[(k >> 8) % 10] : (k >> 8) & 0x3F;
}
static uint32_t reg(void) { return rnd() % 13; }

/* One random instruction of the kind `kind`, in h[]. Returns its half words. */
static int make(int kind, uint16_t *h) {
    static const uint8_t alu[] = {0, 1, 2, 3, 4, 8, 10, 11, 13, 14};
    const uint32_t x = rnd();
    switch (kind) {
    case 0: h[0] = x % 0x4400; return 1;
    case 1: { /* ADD, CMP, MOV with any register */
        const uint32_t d = reg(), m = reg(), op = x % 3;
        if (op == 1 && d < 8 && m < 8) { h[0] = 0x4280 | m << 3 | d; return 1; }
        h[0] = 0x4400 | op << 8 | (d & 8) << 4 | m << 3 | (d & 7);
        return 1;
    }
    case 2: h[0] = 0xB200 | (x & 0xFF); return 1;
    case 3: h[0] = 0xBA00 | (x & 0x3F) | (x & 0x100 ? 0x40 : 0) | (x & 0x300 ? 0 : 0xC0); return 1;
    case 4: { /* constant */
        const uint32_t op = alu[x % 10], s = x >> 8 & 1;
        uint32_t n = reg(), d = reg();
        if ((op == 2 || op == 3) && (x & 0x1000)) n = 15;
        if (s && (op == 0 || op == 4 || op == 8 || op == 13) && (x & 0x2000)) d = 15;
        h[0] = 0xF000 | (x >> 9 & 1) << 10 | op << 5 | s << 4 | n;
        h[1] = (x >> 16 & 7) << 12 | d << 8 | ((x >> 20 & 0xFF) | 1);
        return 2;
    }
    case 5: { /* shifted register */
        const uint32_t op = alu[x % 10], s = x >> 8 & 1;
        uint32_t n = reg(), d = reg();
        if ((op == 2 || op == 3) && (x & 0x1000)) n = 15;
        if (s && (op == 0 || op == 4 || op == 8 || op == 13) && (x & 0x2000)) d = 15;
        h[0] = 0xEA00 | op << 5 | s << 4 | n;
        h[1] = (x >> 16 & 7) << 12 | d << 8 | (x >> 20 & 0xF) << 4 | reg();
        return 2;
    }
    case 6: { /* ADDW, SUBW, MOVW, MOVT, bit fields, saturation */
        static const uint8_t ops[] = {0, 4, 10, 12, 16, 18, 20, 22, 24, 26, 28};
        const uint32_t op = ops[x % 11];
        uint32_t n = reg(), lsb = x >> 8 & 31, w = x >> 13 & 31, i = x >> 18 & 1;
        if (op == 4 || op == 12) n = x >> 20 & 15;
        if (op >= 16) i = 0;
        if (op == 18 || op == 26) lsb |= 1;
        if ((op == 20 || op == 28) && lsb + w > 31) w = 31 - lsb;
        if (op == 22) { if (w < lsb) w = lsb; if (x >> 28 == 0) n = 15; }
        h[0] = 0xF200 | i << 10 | op << 4 | n;
        h[1] = (lsb >> 2) << 12 | reg() << 8 | (lsb & 3) << 6 | w;
        if (op < 16) h[1] = (x >> 8 & 7) << 12 | reg() << 8 | (x >> 11 & 0xFF);
        return 2;
    }
    case 7: /* shifts by a register */
        h[0] = 0xFA00 | (x & 7) << 4 | reg();
        h[1] = 0xF000 | reg() << 8 | reg();
        return 2;
    case 8: { /* extensions, REV, CLZ */
        static const uint8_t ext[] = {0, 1, 4, 5};
        const uint32_t m = reg(), d = reg();
        if (x & 1) { h[0] = 0xFA0F | ext[x >> 1 & 3] << 4; h[1] = 0xF080 | d << 8 | (x >> 4 & 3) << 4 | m; }
        else if (x & 2) { h[0] = 0xFA90 | m; h[1] = 0xF080 | d << 8 | (x >> 4 & 3) << 4 | m; }
        else { h[0] = 0xFAB0 | m; h[1] = 0xF080 | d << 8 | m; }
        return 2;
    }
    case 9: { /* multiply and divide */
        static const uint8_t op[] = {0x80, 0xA0, 0xC0, 0xE0};
        const uint32_t n = reg(), m = reg(), a = reg();
        uint32_t b = reg();
        if (b == a) b = (a + 1) % 13;
        switch (x % 5) {
        case 0: h[0] = 0xFB00 | n; h[1] = (x & 0x100 ? 15 : a) << 12 | b << 8 | m; break;
        case 1: h[0] = 0xFB00 | n; h[1] = a << 12 | b << 8 | 0x10 | m; break;
        case 2: h[0] = 0xFB00 | op[x >> 8 & 3] | n; h[1] = a << 12 | b << 8 | m; if ((x >> 8 & 3) == 3) h[0] = 0xFBC0 | n; break;
        case 3: h[0] = 0xFB90 | n; h[1] = 0xF0F0 | b << 8 | m; break;
        default: h[0] = 0xFBB0 | n; h[1] = 0xF0F0 | b << 8 | m; break;
        }
        if (x % 5 == 2 && (x >> 8 & 3) == 1) h[0] = 0xFBE0 | n; /* UMLAL */
        return 2;
    }
    default: { /* memory: the base points to the middle of the buffer */
        const uint32_t n = reg();
        uint32_t t = reg(), u = reg();
        if (t == n) t = (n + 1) % 13;
        if (u == n || u == t) u = (n + 2) % 13;
        in.r[n] = (uint32_t)(buffer + 32);
        const uint32_t size = x % 3, load = x >> 4 & 1, sign = load && size < 2 ? x >> 5 & 1 : 0;
        switch (kind) {
        case 10: h[0] = 0xF880 | sign << 8 | size << 5 | load << 4 | n; h[1] = t << 12 | (x >> 8 & 0x3F); return 2;
        case 11: {
            const uint32_t puw[] = {4, 6, 1, 3, 5, 7};
            const uint32_t k = puw[(x >> 16) % 6];
            h[0] = 0xF800 | sign << 8 | size << 5 | load << 4 | n;
            h[1] = t << 12 | 0x800 | k << 8 | (x >> 8 & 0x3F);
            if (k == 6 && size != 5) h[1] = t << 12 | 0xE00 | (x >> 8 & 0x3F);
            return 2;
        }
        case 12:
            in.r[u] = x >> 8 & 7;
            h[0] = 0xF800 | sign << 8 | size << 5 | load << 4 | n;
            h[1] = t << 12 | (x >> 12 & 3) << 4 | u;
            return 2;
        case 13: {
            uint32_t list = (rnd() & 0x1FFF) | 3u << (x % 11);
            if (x >> 5 & 1) list &= ~(1u << n); /* W: the base is not in the list */
            if (!(list & (list - 1))) list = 0x1FFF & ~(1u << n);
            if (!load) list &= ~(1u << n);
            h[0] = 0xE800 | (x >> 6 & 1 ? 0x100 : 0x80) | (x >> 5 & 1) << 5 | load << 4 | n;
            h[1] = list;
            return 2;
        }
        default:
            h[0] = 0xE840 | (x >> 5 & 1 ? 0x100 : 0x120) | (x >> 6 & 1) << 7 | (x >> 7 & 1) << 5 | load << 4 | n;
            h[1] = t << 12 | u << 8 | (x >> 8 & 0xF);
            return 2;
        }
    }
    }
}

static void line(uint32_t a, uint32_t b, uint32_t c) {
    char s[32], *p = s;
    const uint32_t v[3] = {a, b, c};
    for (int k = 0; k < 3; ++k) {
        for (int i = 28; i >= 0; i -= 4) *p++ = "0123456789abcdef"[v[k] >> i & 15];
        *p++ = k == 2 ? '\n' : ' ';
    }
    *p = 0;
    semihost(4, s);
}

int main(void) {
    seed = SEED;
    for (uint32_t n = 0; n < 60000; ++n) {
        for (int i = 0; i < 13; ++i) in.r[i] = value();
        in.flags = rnd() & 0xF8000000;
        for (int i = 0; i < 64; ++i) buffer[i] = 0x01020304u * (uint32_t)(i + 1) ^ n;
        uint16_t *h = code;
        const int kind = (int)(rnd() % 15);
        if (kind < 10 && rnd() % 4 == 0) { /* inside IT, with then or else */
            const uint32_t cond = rnd() % 14;
            *h++ = 0xBF00 | cond << 4 | 8;
        }
        uint16_t *first = h;
        h += make(kind, h);
        if ((h - code) & 1) *h++ = 0xBF00;
        *h++ = 0xF8DF; /* ldr.w pc, [pc] */
        *h++ = 0xF000;
        if ((h - code) & 1) *h++ = 0xBF00;
        const uint32_t back = (uint32_t)after | 1;
        *h++ = (uint16_t)back;
        *h++ = (uint16_t)(back >> 16);
        __asm__ volatile("dsb\n isb");
        run();
        uint32_t hash = 2166136261u;
        for (int i = 0; i < 14; ++i) hash = (hash ^ ((uint32_t *)&out)[i]) * 16777619u;
        for (int i = 0; i < 64; ++i) hash = (hash ^ buffer[i]) * 16777619u;
        line(n, (uint32_t)first[0] << 16 | first[1], hash);
    }
    semihost(0x18, (void *)0x20026);
    for (;;) {}
}

extern uint32_t _stack;
static void broke(void) {
    semihost(4, "fault\n");
    semihost(0x18, (void *)0x20023);
    for (;;) {}
}
static void start(void) { main(); }
__attribute__((section(".vectors"), used)) static void *const vectors[16] = {
    &_stack, start, broke, broke, broke, broke, broke};
