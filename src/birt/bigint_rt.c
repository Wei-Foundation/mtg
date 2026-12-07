/* ============================================================================
 * bigint_rt.c -- BlockFlow native `bigint` runtime (compiler-internal)
 *
 * This is NOT an importable .wei library. It is compiled to a raw, position
 * independent .text blob that is EMBEDDED IN mtg.exe and emitted by the
 * compiler into every generated executable that uses the `bigint` type.
 *
 * ABI (MS x64 convention, used for BOTH win64 and elf64 targets -- the
 * compiler always calls this blob with rcx/rdx/r8 and reserves 32 bytes of
 * shadow space):
 *   RCX = Ctx*, RDX = operand A, R8 = operand B. Return value in RAX.
 *
 * The blob has ZERO undefined symbols and ZERO .text relocations: it never
 * calls libc and never references static data. All memory comes from an
 * arena the compiler reserves in the generated program, so the blob can be
 * re-emitted at any address.
 *
 * Ctx (32 bytes, laid out by the compiler in the global data area):
 *   +0   u64  arena_base            first byte of the reserved arena
 *   +8   u64  arena_end             one past the last arena byte
 *   +16  u64  cur                   current bump pointer
 *   +24  u64  chunk_size            reserved for future use
 *
 * Big layout (allocated inside the arena):
 *   i32 sign      -1 / 0 / +1
 *   u32 n         number of used 32-bit limbs
 *   u32 limbs[]   base 2^32, little endian
 * ============================================================================ */

typedef unsigned long long u64;
typedef unsigned int       u32;
typedef int                i32;
typedef long long          i64;
typedef unsigned char      u8;

/* The Ctx is pure DATA: the compiler reserves a dedicated arena in the
   generated program's BSS and points Ctx at it. No function pointers, no
   host calls, no relocations -- the blob stays fully position independent. */
typedef struct {
	u64 arena_base;   /* first byte of the arena                 */
	u64 arena_end;    /* one past the last byte of the arena     */
	u64 cur;          /* current bump pointer                    */
	u64 chunk_size;   /* bytes reserved per Big allocation slot  */
} Ctx;

typedef struct { i32 sign; u32 n; u32 *limbs; } Big;


/* ---- arena allocator ------------------------------------------------------ */
/* Simple bump allocator over the arena the compiler reserved. Allocation is
   16-byte aligned. Running out of arena yields NULL, which every caller
   checks and turns into a runtime panic. */
static void* arena_alloc(Ctx *c, u64 bytes) {
	if (!c || !c->arena_base) return (void*)0;
	u64 p = c->cur;
	if (!p) p = c->arena_base;
	u64 q = p + bytes;
	if (q > c->arena_end) return (void*)0;
	c->cur = (q + 15u) & ~((u64)15u);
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
	if (!r) return (Big*)0;
	/* volatile stores: a merged 8-byte constant store would emit a
	   RIP-relative .rdata reference, which cannot survive re-emission. */
	*(volatile i32*)&r->sign = 0;
	*(volatile u32*)&r->n = 1;
	r->limbs = limb_alloc(c, 1);
	if (!r->limbs) return (Big*)0;
	*(volatile u32*)&r->limbs[0] = 0;
	return r;
}

Big* bi_from_i64(Ctx *c, i64 v) {
	Big *r = (Big*)arena_alloc(c, sizeof(Big));
	if (!r) return (Big*)0;
	u64 a = v < 0 ? (u64)(-(v + 1)) + 1u : (u64)v;
	u32 lo = (u32)a, hi = (u32)(a >> 32);
	r->n = hi ? 2u : 1u;
	r->limbs = limb_alloc(c, r->n);
	if (!r->limbs) return (Big*)0;
	r->limbs[0] = lo;
	if (hi) r->limbs[1] = hi;
	r->sign = (v < 0) ? -1 : (a ? 1 : 0);
	return r;
}

Big* bi_neg(Ctx *c, Big *a) {
	Big *r = (Big*)arena_alloc(c, sizeof(Big));
	if (!r) return (Big*)0;
	r->sign = -a->sign; r->n = a->n; r->limbs = a->limbs;
	return r;
}

/* deep copy: result owns its own limbs */
Big* bi_copy(Ctx *c, Big *a) {
	Big *r = (Big*)arena_alloc(c, sizeof(Big));
	if (!r) return (Big*)0;
	r->sign = a->sign;
	r->n = a->n;
	r->limbs = limb_alloc(c, a->n);
	if (!r->limbs) return (Big*)0;
	u32 i;
	for (i = 0; i < a->n; i++) r->limbs[i] = a->limbs[i];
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
	if (!r) return (Big*)0;
	r->limbs = limb_alloc(c, n + 1);
	if (!r->limbs) return (Big*)0;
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
	if (!r) return (Big*)0;
	r->limbs = limb_alloc(c, a->n);
	if (!r->limbs) return (Big*)0;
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
	if (a->sign == 0) return bi_copy(c, b);
	if (b->sign == 0) return bi_copy(c, a);
	if (a->sign == b->sign) return mag_add(c, a, b, a->sign);
	int m = cmp_mag(a, b);
	if (m == 0) return bi_zero(c);
	return m > 0 ? mag_sub(c, a, b, a->sign) : mag_sub(c, b, a, b->sign);
}

Big* bi_sub(Ctx *c, Big *a, Big *b) {
	if (b->sign == 0) return bi_copy(c, a);
	if (a->sign == 0) return bi_neg(c, b);
	if (a->sign != b->sign) return mag_add(c, a, b, a->sign);
	int m = cmp_mag(a, b);
	if (m == 0) return bi_zero(c);
	return m > 0 ? mag_sub(c, a, b, a->sign) : mag_sub(c, b, a, -a->sign);
}

/* ---- division (binary long division over base 2^32 limbs) -----------------
   Bit-serial long division.  The remainder window holds |b->n|+1 limbs so a
   shifted remainder (which is always < 2*|b|) fits exactly.  Invariant after
   every step: r < |b|, so the quotient bit is 1 iff r >= |b|. */
static int mag_bit(const Big *a, u32 idx) {
	return (int)((a->limbs[idx / 32] >> (idx % 32)) & 1u);
}

/* r holds `win` limbs (little endian); compare against |b| padded to `win` */
static int rem_ge(const u32 *r, u32 win, const Big *b) {
	u32 i = win;
	while (i-- > 0) {
		u32 rv = r[i];
		u32 bv = (i < b->n) ? b->limbs[i] : 0;
		if (rv != bv) return rv > bv;
	}
	return 1;   /* equal counts as >= */
}

/* Fast path: divisor fits in one 32-bit limb.  The long-division loop below
   would shift/subtract the whole window once per BIT even for `/ 3`; here a
   64/32 hardware divide handles a whole limb at a time (O(n) instead of
   O(32n)).  `rem < d < 2^32`, so `rem<<32 | limb` always fits in u64. */
static Big* div_by_limb(Ctx *c, const Big *a, u32 d, Big **rem_out) {
	u32 n = a->n;
	u32 *q = (u32*)arena_alloc(c, (u64)n * 4u + 16u);
	if (!q) return (Big*)0;
	u64 rem = 0;
	u32 i;
	for (i = n; i-- > 0; ) {
		u64 cur = (rem << 32) | a->limbs[i];
		q[i] = (u32)(cur / d);
		rem = cur % d;
	}
	Big *rs = (Big*)arena_alloc(c, sizeof(Big));
	if (!rs) return (Big*)0;
	u32 *rl = limb_alloc(c, 1);
	if (!rl) return (Big*)0;
	rl[0] = (u32)rem;
	rs->limbs = rl;
	rs->n = 1;
	rs->sign = rem ? 1 : 0;
	*rem_out = rs;
	Big *quo = (Big*)arena_alloc(c, sizeof(Big));
	if (!quo) return (Big*)0;
	quo->limbs = q;
	quo->n = n;
	quo->sign = 0;
	trim(quo);
	quo->sign = (quo->n == 1 && quo->limbs[0] == 0) ? 0 : 1;
	return quo;
}

static Big* mag_divmod(Ctx *c, const Big *a, const Big *b, Big **rem_out) {
	if (b->n == 1 && b->limbs[0] == 0) return (Big*)0;   /* divide by zero */
	if (b->n == 1) return div_by_limb(c, a, b->limbs[0], rem_out);
	u32 top = a->n * 32u;
	while (top > 0 && !mag_bit(a, top - 1)) top--;       /* strip leading zeros */
	if (top == 0) {
		*rem_out = bi_zero(c);
		return bi_zero(c);
	}
	u32 qn = (top + 31u) / 32u;
	u32 win = b->n + 1u;                                 /* remainder window */
	u32 *q = (u32*)arena_alloc(c, (u64)qn * 4u + 16u);
	u32 *r = (u32*)arena_alloc(c, (u64)win * 4u + 16u);
	if (!q || !r) return (Big*)0;
	u32 i, k;
	for (i = 0; i < qn; i++) q[i] = 0;
	for (i = 0; i < win; i++) r[i] = 0;
	for (i = top; i-- > 0; ) {
		/* r = r*2 + bit */
		u32 carry = (u32)mag_bit(a, i);
		for (k = 0; k < win; k++) {
			u32 nc = r[k] >> 31;
			r[k] = (r[k] << 1) | carry;
			carry = nc;
		}
		/* r < 2*|b| <= 2^(32*(n+1)), so no overflow past the window */
		if (rem_ge(r, win, b)) {
			u64 borrow = 0;
			for (k = 0; k < win; k++) {
				u64 bv = (k < b->n) ? b->limbs[k] : 0;
				u64 d = (u64)r[k] - bv - borrow;
				r[k] = (u32)d;
				borrow = (d >> 63) & 1u;
			}
			/* the borrow out of the low window must clear the top limb:
			   r < 2*|b| means the top limb is 0 or 1, and after the
			   subtraction the remainder is < |b| so it must become 0. */
			r[win - 1] = (u32)((u64)r[win - 1] - borrow);
			q[i / 32u] |= (u32)1u << (i % 32u);
		}
	}
	/* build remainder Big */
	Big *rem = (Big*)arena_alloc(c, sizeof(Big));
	if (!rem) return (Big*)0;
	u32 *rl = (u32*)arena_alloc(c, (u64)b->n * 4u + 16u);
	if (!rl) return (Big*)0;
	u32 m = b->n;
	while (m > 1 && r[m - 1] == 0) m--;
	for (i = 0; i < m; i++) rl[i] = r[i];
	rem->limbs = rl;
	rem->n = m;
	rem->sign = 0;
	trim(rem);
	/* sign 0 means "value is zero" in this representation, so a non-zero
	   magnitude must carry sign = +1 */
	if (!(rem->n == 1 && rem->limbs[0] == 0)) rem->sign = 1;
	*rem_out = rem;
	/* build quotient Big */
	Big *quo = (Big*)arena_alloc(c, sizeof(Big));
	if (!quo) return (Big*)0;
	u32 *ql = (u32*)arena_alloc(c, (u64)qn * 4u + 16u);
	if (!ql) return (Big*)0;
	for (i = 0; i < qn; i++) ql[i] = q[i];
	quo->limbs = ql;
	quo->n = qn;
	quo->sign = 0;
	trim(quo);
	if (quo->n == 1 && quo->limbs[0] == 0) quo->sign = 0;
	else quo->sign = 1;
	return quo;
}

Big* bi_div(Ctx *c, Big *a, Big *b) {
	if (!b || b->sign == 0) return (Big*)0;
	Big *rem = (Big*)0;
	Big *q = mag_divmod(c, a, b, &rem);
	if (!q) return (Big*)0;
	q->sign = 0;
	if (a->sign != 0) {
		q->sign = (a->sign == b->sign) ? 1 : -1;
		if (q->n == 1 && q->limbs[0] == 0) q->sign = 0;
	}
	return q;
}

Big* bi_mod(Ctx *c, Big *a, Big *b) {
	if (!b || b->sign == 0) return (Big*)0;
	Big *rem = (Big*)0;
	Big *q = mag_divmod(c, a, b, &rem);
	if (!rem) return (Big*)0;
	/* the remainder takes the sign of the dividend (truncated division) */
	int is_zero = (rem->n == 1 && rem->limbs[0] == 0);
	rem->sign = is_zero ? 0 : (a->sign < 0 ? -1 : 1);
	return rem;
}

/* ---- schoolbook multiply -------------------------------------------------- */Big* bi_mul(Ctx *c, Big *a, Big *b) {
	if (a->sign == 0 || b->sign == 0) return bi_zero(c);
	u32 n = a->n + b->n;
	Big *r = (Big*)arena_alloc(c, sizeof(Big));
	if (!r) return (Big*)0;
	u32 *t = limb_alloc(c, n);
	if (!t) return (Big*)0;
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
	u32 n = a->n + 1;
	Big *r = (Big*)arena_alloc(c, sizeof(Big));
	if (!r) return (Big*)0;
	u32 *t = limb_alloc(c, n);
	if (!t) return (Big*)0;
	u64 carry = d;
	u32 i;
	for (i = 0; i < a->n; i++) {
		u64 cur = (u64)a->limbs[i] * (u64)m + carry;
		t[i] = (u32)cur;
		carry = cur >> 32;
	}
	if (carry) { t[a->n] = (u32)carry; r->n = a->n + 1; }
	else       { r->n = a->n; }
	r->limbs = t;
	/* promote zero -> positive when a nonzero digit was folded in */
	r->sign = a->sign;
	if (r->sign == 0 && d != 0) r->sign = 1;
	trim(r);
	return r;
}

Big* bi_parse(Ctx *c, const char *s) {
	Big *r = bi_zero(c);
	if (!r) return (Big*)0;
	int neg = 0;
	if (*s == '-') { neg = 1; s++; }
	else if (*s == '+') s++;
	while (*s >= '0' && *s <= '9') {
		u32 d = (u32)(*s - '0');
		Big *nx = mul_small_add(c, r, 10u, d);
		if (!nx) return (Big*)0;
		r = nx;
		s++;
	}
	if (neg && r->sign) r->sign = -r->sign;
	return r;
}

/* ---- decimal conversion --------------------------------------------------- */
/* Writes the decimal representation (with leading '-' if negative) into a
   freshly allocated buffer and returns it NUL-terminated. The buffer lives
   in the arena, so it is reclaimed with the rest at program exit. */
char* bi_str(Ctx *c, Big *a) {
	/* upper bound: one decimal digit per 32-bit limb is < 10, so 10*n + 3
	   bytes always suffice (plus sign and NUL). */
	u64 cap = (u64)a->n * 10u + 4u;
	char *out = (char*)arena_alloc(c, cap);
	if (!out) return (char*)0;
	u32 pos = 0;
	if (a->sign == 0) { out[0] = '0'; out[1] = 0; return out; }
	if (a->sign < 0) out[pos++] = '-';
	/* scratch: divide the magnitude by 10 repeatedly. The digit buffer must
	   be a SEPARATE allocation: writing digits forward from the tail of
	   `out` would run past the end of that buffer. */
	u32 *limbs = (u32*)arena_alloc(c, (u64)a->n * 4u + 16u);
	if (!limbs) return (char*)0;
	/* Divide by 10^9 instead of 10: one 64/32 hardware divide per limb per
	   NINE digits instead of one per digit.  Scratch needs room for the
	   rounded-up 9-digit chunks (at most 10*n + 8 bytes). */
	char *tmp = (char*)arena_alloc(c, cap + 32u);
	if (!tmp) return (char*)0;
	u32 n = a->n;
	u32 k;
	for (k = 0; k < n; k++) limbs[k] = a->limbs[k];
	/* digits are produced least-significant chunk first, 9 digits per chunk */
	u32 tpos = 0;
	while (n > 0) {
		u64 rem = 0;
		u32 j;
		for (j = n; j-- > 0; ) {
			u64 cur = (rem << 32) | limbs[j];
			limbs[j] = (u32)(cur / 1000000000u);
			rem = cur % 1000000000u;
		}
		for (k = 0; k < 9; k++) {
			tmp[tpos++] = (char)('0' + (u32)(rem % 10u));
			rem /= 10u;
		}
		while (n > 1 && limbs[n - 1] == 0) n--;
		if (n == 1 && limbs[0] == 0) break;
	}
	/* the top chunk is zero-padded; strip those leading zeros */
	while (tpos > 1 && tmp[tpos - 1] == '0') tpos--;
	u32 q;
	for (q = 0; q < tpos; q++) out[pos + q] = tmp[tpos - 1 - q];
	out[pos + tpos] = 0;
	return out;
}
