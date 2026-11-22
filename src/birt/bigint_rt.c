/* ============================================================================
 * bigint_rt.c -- BlockFlow native `bigint` runtime
 *
 * Freestanding, position-independent, no libc. Compiled to a raw .text blob
 * and embedded in mtg.exe, which emits it into every generated executable.
 * This is compiler-provided runtime, NOT an importable .wei library.
 *
 * ABI (Win64 / SysV shared convention used by the emitter):
 *   Ctx* first arg in RCX, operands in RDX/R8/R9. Returns in RAX.
 *   Ctx { u64 cur; u64 end; } -- bump arena, two adjacent 8-byte globals.
 *
 * Big layout (allocated from arena, 16-byte header followed by limbs):
 *   u32 sign      -1 / 0 / +1
 *   u32 n         number of used 32-bit limbs
 *   u32* limbs    pointer to the limb array (contiguous, right after header)
 *   limbs are base 2^32, little endian, little-endian limb order.
 * ============================================================================ */

typedef unsigned long long u64;
typedef unsigned int       u32;
typedef long long          i64;
typedef unsigned char      u8;

typedef struct { u64 cur; u64 end; } Ctx;
typedef struct { u32 sign; u32 n; u32 *limbs; } Big;

/* ---- arena helpers -------------------------------------------------------- */
static void* arena_alloc(Ctx *c, u64 bytes) {
    u64 p  = c->cur;
    u64 q  = p + bytes;
    /* arena exhaustion: wrap to a poisoned address so the caller faults loudly
       instead of silently corrupting. Generated programs reserve 8 MiB, far
       beyond any practical limb count. */
    if (q > c->end) { c->cur = c->end; return (void*)c->end; }
    c->cur = (q + 15) & ~((u64)15);
    return (void*)p;
}

static u32* limb_alloc(Ctx *c, u32 n) {
    return (u32*)arena_alloc(c, (u64)n * 4u + 16u);
}

/* ---- normalization / construction ---------------------------------------- */
static void trim(Big *b) {
    while (b->n > 1 && b->limbs[b->n - 1] == 0) b->n--;
    if (b->n == 1 && b->limbs[0] == 0) b->sign = 0;
}

/* magnitude compare: returns -1/0/1 ignoring sign */
static int cmp_mag(const Big *a, const Big *b) {
    if (a->n != b->n) return a->n < b->n ? -1 : 1;
    u32 i = a->n;
    while (i-- > 0) {
        if (a->limbs[i] != b->limbs[i]) return a->limbs[i] < b->limbs[i] ? -1 : 1;
    }
    return 0;
}

Big* bi_zero(Ctx *c) {
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    r->sign = 0; r->n = 1;
    r->limbs = limb_alloc(c, 1);
    r->limbs[0] = 0;
    return r;
}

Big* bi_from_i64(Ctx *c, i64 v) {
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    u64 a = v < 0 ? (u64)(-(v + 1)) + 1u : (u64)v;
    u32 lo = (u32)a, hi = (u32)(a >> 32);
    r->n = hi ? 2u : 1u;
    r->limbs = limb_alloc(c, r->n);
    r->limbs[0] = lo;
    if (hi) r->limbs[1] = hi;
    r->sign = (v < 0) ? -1 : (a ? 1 : 0);
    return r;
}

Big* bi_neg(Ctx *c, Big *a) {
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    r->sign = -a->sign; r->n = a->n; r->limbs = a->limbs;
    return r;
}

/* ---- sign-aware comparison ------------------------------------------------ */
i64 bi_cmp(Ctx *c, Big *a, Big *b) {
    (void)c;
    if (a->sign != b->sign) return a->sign < b->sign ? -1 : 1;
    if (a->sign == 0) return 0;
    int m = cmp_mag(a, b);
    return a->sign > 0 ? (i64)m : (i64)-m;
}

i64 bi_sign(Ctx *c, Big *a) { (void)c; return (i64)a->sign; }

/* ---- magnitude add/sub (operands same sign / a>=b) ------------------------ */
static Big* mag_add(Ctx *c, Big *a, Big *b, int sign) {
    u32 n = a->n > b->n ? a->n : b->n;
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    r->limbs = limb_alloc(c, n + 1);
    u64 carry = 0;
    u32 i;
    for (i = 0; i < n; i++) {
        u64 s = carry;
        if (i < a->n) s += a->limbs[i];
        if (i < b->n) s += b->limbs[i];
        r->limbs[i] = (u32)s;
        carry = s >> 32;
    }
    r->n = n;
    if (carry) { r->limbs[n] = (u32)carry; r->n++; }
    r->sign = sign;
    trim(r);
    return r;
}

/* assumes |a| >= |b| */
static Big* mag_sub(Ctx *c, Big *a, Big *b, int sign) {
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    r->limbs = limb_alloc(c, a->n);
    i64 borrow = 0;
    u32 i;
    for (i = 0; i < a->n; i++) {
        i64 d = (i64)a->limbs[i] - borrow - (i < b->n ? (i64)b->limbs[i] : 0);
        if (d < 0) { d += ((i64)1 << 32); borrow = 1; } else borrow = 0;
        r->limbs[i] = (u32)d;
    }
    r->n = a->n;
    r->sign = sign;
    trim(r);
    return r;
}

Big* bi_add(Ctx *c, Big *a, Big *b) {
    if (a->sign == 0) return b;
    if (b->sign == 0) return a;
    if (a->sign == b->sign) return mag_add(c, a, b, a->sign);
    int m = cmp_mag(a, b);
    if (m == 0) return bi_zero(c);
    return m > 0 ? mag_sub(c, a, b, a->sign) : mag_sub(c, b, a, b->sign);
}

Big* bi_sub(Ctx *c, Big *a, Big *b) {
    if (b->sign == 0) return a;
    if (a->sign == 0) return bi_neg(c, b);
    if (a->sign != b->sign) return mag_add(c, a, b, a->sign);
    int m = cmp_mag(a, b);
    if (m == 0) return bi_zero(c);
    return m > 0 ? mag_sub(c, a, b, a->sign) : mag_sub(c, b, a, -a->sign);
}

/* ---- schoolbook multiply -------------------------------------------------- */
Big* bi_mul(Ctx *c, Big *a, Big *b) {
    if (a->sign == 0 || b->sign == 0) return bi_zero(c);
    u32 n = a->n + b->n;
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    u32 *t = limb_alloc(c, n);
    u32 i, j;
    for (i = 0; i < n; i++) t[i] = 0;
    for (i = 0; i < a->n; i++) {
        u64 carry = 0;
        for (j = 0; j < b->n; j++) {
            /* max = (2^32-1)^2 + (2^32-1) + (2^32-1) = 2^64-1 : fits u64 */
            u64 cur = (u64)t[i + j] + (u64)a->limbs[i] * (u64)b->limbs[j] + carry;
            t[i + j] = (u32)cur;
            carry = cur >> 32;
        }
        t[i + b->n] = (u32)carry;
    }
    r->limbs = t; r->n = n;
    r->sign = a->sign == b->sign ? 1 : -1;
    trim(r);
    return r;
}

/* ---- multiply by small / parse decimal ------------------------------------ */
static Big* mul_small_add(Ctx *c, Big *a, u32 m, u32 d) {
    if (a->sign == 0 && d == 0) return bi_zero(c);
    u32 n = a->n + 1;
    Big *r = (Big*)arena_alloc(c, sizeof(Big));
    u32 *t = limb_alloc(c, n);
    u64 carry = d;
    u32 i;
    for (i = 0; i < a->n; i++) {
        u64 cur = (u64)a->limbs[i] * (u64)m + carry;
        t[i] = (u32)cur;
        carry = cur >> 32;
    }
    if (carry) { t[a->n] = (u32)carry; r->n = a->n + 1; }
    else       { r->n = a->n; }
    r->limbs = t; r->sign = a->sign;
    trim(r);
    return r;
}

Big* bi_parse(Ctx *c, const char *s) {
    Big *r = bi_zero(c);
    int neg = 0;
    if (*s == '-') { neg = 1; s++; }
    else if (*s == '+') s++;
    while (*s >= '0' && *s <= '9') {
        u32 d = (u32)(*s - '0');
        r = mul_small_add(c, r, 10u, d);
        s++;
    }
    if (neg && r->sign) r->sign = -r->sign;
    return r;
}

/* ---- decimal conversion --------------------------------------------------- */
/* Writes decimal digits (with leading '-' if negative) into out, NUL-terminated.
   Uses repeated division of the magnitude by 10 with u64 intermediates:
   rem = (rem<<32)|limb fits in u64 since limb < 2^32 and rem < 10. */
u32 bi_str(Ctx *c, Big *a, char *out) {
    (void)c;
    u32 pos = 0;
    if (a->sign == 0) { out[0] = '0'; out[1] = 0; return 1; }
    if (a->sign < 0) out[pos++] = '-';
    char *rev = (char*)0; /* no malloc: use a fixed scratch in out via two-pass */
    (void)rev;
    /* Copy magnitude limbs to a scratch region is avoided by dividing in place
       through a local array capped at 4096 digits (caller supplies >=8192 bytes
       at out). We build digits forward into a temp then reverse in place. */
    char *tmp = out + 4100;
    u32 tpos = 0;
    /* Work on a copy of limbs in a stack array (max 1024 limbs) */
    u32 limbs[1024];
    u32 n = a->n;
    if (n > 1024) n = 1024;
    u32 k;
    for (k = 0; k < n; k++) limbs[k] = a->limbs[k];
    while (n > 0) {
        u64 rem = 0;
        u32 j;
        for (j = n; j-- > 0; ) {
            u64 cur = (rem << 32) | limbs[j];
            limbs[j] = (u32)(cur / 10u);
            rem = cur % 10u;
        }
        tmp[tpos++] = (char)('0' + (u32)rem);
        while (n > 1 && limbs[n - 1] == 0) n--;
        if (n == 1 && limbs[0] == 0) break;
    }
    /* reverse tmp into out starting at pos */
    u32 q;
    for (q = 0; q < tpos; q++) out[pos + q] = tmp[tpos - 1 - q];
    out[pos + tpos] = 0;
    return pos + tpos;
}
