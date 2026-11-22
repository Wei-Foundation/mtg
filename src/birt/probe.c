typedef unsigned long long u64;
typedef unsigned int u32;
typedef long long i64;

typedef struct { u32 sign; u32 n; u32 *limbs; } Big;

static Big* bi_add(u64 *arena, Big *a, Big *b) {
    u32 n = a->n > b->n ? a->n : b->n;
    u64 carry = 0;
    Big *r = (Big*)*arena;
    *arena += sizeof(Big) + n * 4 + 16;
    r->limbs = (u32*)(r + 1);
    r->n = n;
    for (u32 i = 0; i < n; i++) {
        u64 s = carry;
        if (i < a->n) s += a->limbs[i];
        if (i < b->n) s += b->limbs[i];
        r->limbs[i] = (u32)s;
        carry = s >> 32;
    }
    if (carry) { r->limbs[n] = (u32)carry; r->n++; }
    r->sign = a->sign;
    return r;
}

u64 probe(u64 *arena, Big *a, Big *b) { return (u64)bi_add(arena, a, b); }
