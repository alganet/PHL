/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#include "sxtypes.h"
#include "sxmacros.h"
#include "sxdigest.h"
#include "sxstr.h"

#ifndef PH7_DISABLE_HASH_FUNC
/*
 * This code implements the MD5 message-digest algorithm.
 * The algorithm is due to Ron Rivest.This code was
 * written by Colin Plumb in 1993, no copyright is claimed.
 * This code is in the public domain; do with it what you wish.
 *
 * Equivalent code is available from RSA Data Security, Inc.
 * This code has been tested against that, and is equivalent,
 * except that you don't need to include two pages of legalese
 * with every copy.
 *
 * To compute the message digest of a chunk of bytes, declare an
 * MD5Context structure, pass it to MD5Init, call MD5Update as
 * needed on buffers full of bytes, and then call MD5Final, which
 * will fill a supplied 16-byte array with the digest.
 */
#define SX_MD5_BINSZ	16
#define SX_MD5_HEXSZ	32
/*
 * Note: this code is harmless on little-endian machines.
 */
static void byteReverse (unsigned char *buf, unsigned longs)
{
	sxu32 t;
        do {
                t = (sxu32)((unsigned)buf[3]<<8 | buf[2]) << 16 |
                            ((unsigned)buf[1]<<8 | buf[0]);
                *(sxu32*)buf = t;
                buf += 4;
        } while (--longs);
}
/* The four core functions - F1 is optimized somewhat */

/* #define F1(x, y, z) (x & y | ~x & z) */
#ifdef F1
#undef F1
#endif
#ifdef F2
#undef F2
#endif
#ifdef F3
#undef F3
#endif
#ifdef F4
#undef F4
#endif

#define F1(x, y, z) (z ^ (x & (y ^ z)))
#define F2(x, y, z) F1(z, x, y)
#define F3(x, y, z) (x ^ y ^ z)
#define F4(x, y, z) (y ^ (x | ~z))

/* This is the central step in the MD5 algorithm.*/
#define SX_MD5STEP(f, w, x, y, z, data, s) \
        ( w += f(x, y, z) + data,  w = w<<s | w>>(32-s),  w += x )

/*
 * The core of the MD5 algorithm, this alters an existing MD5 hash to
 * reflect the addition of 16 longwords of new data.MD5Update blocks
 * the data and converts bytes into longwords for this routine.
 */
static void MD5Transform(sxu32 buf[4], const sxu32 in[16])
{
	register sxu32 a, b, c, d;

        a = buf[0];
        b = buf[1];
        c = buf[2];
        d = buf[3];

        SX_MD5STEP(F1, a, b, c, d, in[ 0]+0xd76aa478,  7);
        SX_MD5STEP(F1, d, a, b, c, in[ 1]+0xe8c7b756, 12);
        SX_MD5STEP(F1, c, d, a, b, in[ 2]+0x242070db, 17);
        SX_MD5STEP(F1, b, c, d, a, in[ 3]+0xc1bdceee, 22);
        SX_MD5STEP(F1, a, b, c, d, in[ 4]+0xf57c0faf,  7);
        SX_MD5STEP(F1, d, a, b, c, in[ 5]+0x4787c62a, 12);
        SX_MD5STEP(F1, c, d, a, b, in[ 6]+0xa8304613, 17);
        SX_MD5STEP(F1, b, c, d, a, in[ 7]+0xfd469501, 22);
        SX_MD5STEP(F1, a, b, c, d, in[ 8]+0x698098d8,  7);
        SX_MD5STEP(F1, d, a, b, c, in[ 9]+0x8b44f7af, 12);
        SX_MD5STEP(F1, c, d, a, b, in[10]+0xffff5bb1, 17);
        SX_MD5STEP(F1, b, c, d, a, in[11]+0x895cd7be, 22);
        SX_MD5STEP(F1, a, b, c, d, in[12]+0x6b901122,  7);
        SX_MD5STEP(F1, d, a, b, c, in[13]+0xfd987193, 12);
        SX_MD5STEP(F1, c, d, a, b, in[14]+0xa679438e, 17);
        SX_MD5STEP(F1, b, c, d, a, in[15]+0x49b40821, 22);

        SX_MD5STEP(F2, a, b, c, d, in[ 1]+0xf61e2562,  5);
        SX_MD5STEP(F2, d, a, b, c, in[ 6]+0xc040b340,  9);
        SX_MD5STEP(F2, c, d, a, b, in[11]+0x265e5a51, 14);
        SX_MD5STEP(F2, b, c, d, a, in[ 0]+0xe9b6c7aa, 20);
        SX_MD5STEP(F2, a, b, c, d, in[ 5]+0xd62f105d,  5);
        SX_MD5STEP(F2, d, a, b, c, in[10]+0x02441453,  9);
        SX_MD5STEP(F2, c, d, a, b, in[15]+0xd8a1e681, 14);
        SX_MD5STEP(F2, b, c, d, a, in[ 4]+0xe7d3fbc8, 20);
        SX_MD5STEP(F2, a, b, c, d, in[ 9]+0x21e1cde6,  5);
        SX_MD5STEP(F2, d, a, b, c, in[14]+0xc33707d6,  9);
        SX_MD5STEP(F2, c, d, a, b, in[ 3]+0xf4d50d87, 14);
        SX_MD5STEP(F2, b, c, d, a, in[ 8]+0x455a14ed, 20);
        SX_MD5STEP(F2, a, b, c, d, in[13]+0xa9e3e905,  5);
        SX_MD5STEP(F2, d, a, b, c, in[ 2]+0xfcefa3f8,  9);
        SX_MD5STEP(F2, c, d, a, b, in[ 7]+0x676f02d9, 14);
        SX_MD5STEP(F2, b, c, d, a, in[12]+0x8d2a4c8a, 20);

        SX_MD5STEP(F3, a, b, c, d, in[ 5]+0xfffa3942,  4);
        SX_MD5STEP(F3, d, a, b, c, in[ 8]+0x8771f681, 11);
        SX_MD5STEP(F3, c, d, a, b, in[11]+0x6d9d6122, 16);
        SX_MD5STEP(F3, b, c, d, a, in[14]+0xfde5380c, 23);
        SX_MD5STEP(F3, a, b, c, d, in[ 1]+0xa4beea44,  4);
        SX_MD5STEP(F3, d, a, b, c, in[ 4]+0x4bdecfa9, 11);
        SX_MD5STEP(F3, c, d, a, b, in[ 7]+0xf6bb4b60, 16);
        SX_MD5STEP(F3, b, c, d, a, in[10]+0xbebfbc70, 23);
        SX_MD5STEP(F3, a, b, c, d, in[13]+0x289b7ec6,  4);
        SX_MD5STEP(F3, d, a, b, c, in[ 0]+0xeaa127fa, 11);
        SX_MD5STEP(F3, c, d, a, b, in[ 3]+0xd4ef3085, 16);
        SX_MD5STEP(F3, b, c, d, a, in[ 6]+0x04881d05, 23);
        SX_MD5STEP(F3, a, b, c, d, in[ 9]+0xd9d4d039,  4);
        SX_MD5STEP(F3, d, a, b, c, in[12]+0xe6db99e5, 11);
        SX_MD5STEP(F3, c, d, a, b, in[15]+0x1fa27cf8, 16);
        SX_MD5STEP(F3, b, c, d, a, in[ 2]+0xc4ac5665, 23);

        SX_MD5STEP(F4, a, b, c, d, in[ 0]+0xf4292244,  6);
        SX_MD5STEP(F4, d, a, b, c, in[ 7]+0x432aff97, 10);
        SX_MD5STEP(F4, c, d, a, b, in[14]+0xab9423a7, 15);
        SX_MD5STEP(F4, b, c, d, a, in[ 5]+0xfc93a039, 21);
        SX_MD5STEP(F4, a, b, c, d, in[12]+0x655b59c3,  6);
        SX_MD5STEP(F4, d, a, b, c, in[ 3]+0x8f0ccc92, 10);
        SX_MD5STEP(F4, c, d, a, b, in[10]+0xffeff47d, 15);
        SX_MD5STEP(F4, b, c, d, a, in[ 1]+0x85845dd1, 21);
        SX_MD5STEP(F4, a, b, c, d, in[ 8]+0x6fa87e4f,  6);
        SX_MD5STEP(F4, d, a, b, c, in[15]+0xfe2ce6e0, 10);
        SX_MD5STEP(F4, c, d, a, b, in[ 6]+0xa3014314, 15);
        SX_MD5STEP(F4, b, c, d, a, in[13]+0x4e0811a1, 21);
        SX_MD5STEP(F4, a, b, c, d, in[ 4]+0xf7537e82,  6);
        SX_MD5STEP(F4, d, a, b, c, in[11]+0xbd3af235, 10);
        SX_MD5STEP(F4, c, d, a, b, in[ 2]+0x2ad7d2bb, 15);
        SX_MD5STEP(F4, b, c, d, a, in[ 9]+0xeb86d391, 21);

        buf[0] += a;
        buf[1] += b;
        buf[2] += c;
        buf[3] += d;
}
/*
 * Update context to reflect the concatenation of another buffer full
 * of bytes.
 */
PH7_PRIVATE void MD5Update(MD5Context *ctx, const unsigned char *buf, unsigned int len)
{
	sxu32 t;

        /* Update bitcount */
        t = ctx->bits[0];
        if ((ctx->bits[0] = t + ((sxu32)len << 3)) < t)
                ctx->bits[1]++; /* Carry from low to high */
        ctx->bits[1] += len >> 29;
        t = (t >> 3) & 0x3f;    /* Bytes already in shsInfo->data */
        /* Handle any leading odd-sized chunks */
        if ( t ) {
                unsigned char *p = (unsigned char *)ctx->in + t;

                t = 64-t;
                if (len < t) {
                        SyMemcpy(buf,p,len);
                        return;
                }
                SyMemcpy(buf,p,t);
                byteReverse(ctx->in, 16);
                MD5Transform(ctx->buf, (sxu32*)ctx->in);
                buf += t;
                len -= t;
        }
        /* Process data in 64-byte chunks */
        while (len >= 64) {
                SyMemcpy(buf,ctx->in,64);
                byteReverse(ctx->in, 16);
                MD5Transform(ctx->buf, (sxu32*)ctx->in);
                buf += 64;
                len -= 64;
        }
        /* Handle any remaining bytes of data.*/
        SyMemcpy(buf,ctx->in,len);
}
/*
 * Final wrapup - pad to 64-byte boundary with the bit pattern
 * 1 0* (64-bit count of bits processed, MSB-first)
 */
PH7_PRIVATE void MD5Final(unsigned char digest[16], MD5Context *ctx){
        unsigned count;
        unsigned char *p;

        /* Compute number of bytes mod 64 */
        count = (ctx->bits[0] >> 3) & 0x3F;

        /* Set the first char of padding to 0x80.This is safe since there is
           always at least one byte free */
        p = ctx->in + count;
        *p++ = 0x80;

        /* Bytes of padding needed to make 64 bytes */
        count = 64 - 1 - count;

        /* Pad out to 56 mod 64 */
        if (count < 8) {
                /* Two lots of padding:  Pad the first block to 64 bytes */
               SyZero(p,count);
                byteReverse(ctx->in, 16);
                MD5Transform(ctx->buf, (sxu32*)ctx->in);

                /* Now fill the next block with 56 bytes */
                SyZero(ctx->in,56);
        } else {
                /* Pad block to 56 bytes */
                SyZero(p,count-8);
        }
        byteReverse(ctx->in, 14);

        /* Append length in bits and transform */
        ((sxu32*)ctx->in)[ 14 ] = ctx->bits[0];
        ((sxu32*)ctx->in)[ 15 ] = ctx->bits[1];

        MD5Transform(ctx->buf, (sxu32*)ctx->in);
        byteReverse((unsigned char *)ctx->buf, 4);
        SyMemcpy(ctx->buf,digest,0x10);
        SyZero(ctx,sizeof(ctx));    /* In case it's sensitive */
}
#undef F1
#undef F2
#undef F3
#undef F4
PH7_PRIVATE sxi32 MD5Init(MD5Context *pCtx)
{
	pCtx->buf[0] = 0x67452301;
    pCtx->buf[1] = 0xefcdab89;
    pCtx->buf[2] = 0x98badcfe;
    pCtx->buf[3] = 0x10325476;
    pCtx->bits[0] = 0;
    pCtx->bits[1] = 0;

   return SXRET_OK;
}
PH7_PRIVATE sxi32 SyMD5Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[16])
{
	MD5Context sCtx;
	MD5Init(&sCtx);
	MD5Update(&sCtx,(const unsigned char *)pIn,nLen);
	MD5Final(zDigest,&sCtx);
	return SXRET_OK;
}
/*
 * SHA-1 in C
 * By Steve Reid <steve@edmweb.com>
 * Status: Public Domain
 */
/*
 * blk0() and blk() perform the initial expand.
 * I got the idea of expanding during the round function from SSLeay
 *
 * blk0le() for little-endian and blk0be() for big-endian.
 */
#if __GNUC__ && (defined(__i386__) || defined(__x86_64__))
/*
 * GCC by itself only generates left rotates.  Use right rotates if
 * possible to be kinder to dinky implementations with iterative rotate
 * instructions.
 */
#define SHA_ROT(op, x, k) \
        ({ unsigned int y; asm(op " %1,%0" : "=r" (y) : "I" (k), "0" (x)); y; })
#define rol(x,k) SHA_ROT("roll", x, k)
#define ror(x,k) SHA_ROT("rorl", x, k)

#else
/* Generic C equivalent */
#define SHA_ROT(x,l,r) ((x) << (l) | (x) >> (r))
#define rol(x,k) SHA_ROT(x,k,32-(k))
#define ror(x,k) SHA_ROT(x,32-(k),k)
#endif

#define blk0le(i) (block[i] = (ror(block[i],8)&0xFF00FF00) \
    |(rol(block[i],8)&0x00FF00FF))
#define blk0be(i) block[i]
#define blk(i) (block[i&15] = rol(block[(i+13)&15]^block[(i+8)&15] \
    ^block[(i+2)&15]^block[i&15],1))

/*
 * (R0+R1), R2, R3, R4 are the different operations (rounds) used in SHA1
 *
 * Rl0() for little-endian and Rb0() for big-endian.  Endianness is
 * determined at run-time.
 */
#define Rl0(v,w,x,y,z,i) \
    z+=((w&(x^y))^y)+blk0le(i)+0x5A827999+rol(v,5);w=ror(w,2);
#define Rb0(v,w,x,y,z,i) \
    z+=((w&(x^y))^y)+blk0be(i)+0x5A827999+rol(v,5);w=ror(w,2);
#define R1(v,w,x,y,z,i) \
    z+=((w&(x^y))^y)+blk(i)+0x5A827999+rol(v,5);w=ror(w,2);
#define R2(v,w,x,y,z,i) \
    z+=(w^x^y)+blk(i)+0x6ED9EBA1+rol(v,5);w=ror(w,2);
#define R3(v,w,x,y,z,i) \
    z+=(((w|x)&y)|(w&x))+blk(i)+0x8F1BBCDC+rol(v,5);w=ror(w,2);
#define R4(v,w,x,y,z,i) \
    z+=(w^x^y)+blk(i)+0xCA62C1D6+rol(v,5);w=ror(w,2);

/*
 * Hash a single 512-bit block. This is the core of the algorithm.
 */
#define a qq[0]
#define b qq[1]
#define c qq[2]
#define d qq[3]
#define e qq[4]

static void SHA1Transform(unsigned int state[5], const unsigned char *buffer)
{
  unsigned int qq[5]; /* a, b, c, d, e; */
  static int one = 1;
  unsigned int block[16];
  SyMemcpy(buffer,(void *)block,64);
  SyMemcpy(state,qq,5*sizeof(unsigned int));

  /* Copy context->state[] to working vars */
  /*
  a = state[0];
  b = state[1];
  c = state[2];
  d = state[3];
  e = state[4];
  */

  /* 4 rounds of 20 operations each. Loop unrolled. */
  if( 1 == *(unsigned char*)&one ){
    Rl0(a,b,c,d,e, 0); Rl0(e,a,b,c,d, 1); Rl0(d,e,a,b,c, 2); Rl0(c,d,e,a,b, 3);
    Rl0(b,c,d,e,a, 4); Rl0(a,b,c,d,e, 5); Rl0(e,a,b,c,d, 6); Rl0(d,e,a,b,c, 7);
    Rl0(c,d,e,a,b, 8); Rl0(b,c,d,e,a, 9); Rl0(a,b,c,d,e,10); Rl0(e,a,b,c,d,11);
    Rl0(d,e,a,b,c,12); Rl0(c,d,e,a,b,13); Rl0(b,c,d,e,a,14); Rl0(a,b,c,d,e,15);
  }else{
    Rb0(a,b,c,d,e, 0); Rb0(e,a,b,c,d, 1); Rb0(d,e,a,b,c, 2); Rb0(c,d,e,a,b, 3);
    Rb0(b,c,d,e,a, 4); Rb0(a,b,c,d,e, 5); Rb0(e,a,b,c,d, 6); Rb0(d,e,a,b,c, 7);
    Rb0(c,d,e,a,b, 8); Rb0(b,c,d,e,a, 9); Rb0(a,b,c,d,e,10); Rb0(e,a,b,c,d,11);
    Rb0(d,e,a,b,c,12); Rb0(c,d,e,a,b,13); Rb0(b,c,d,e,a,14); Rb0(a,b,c,d,e,15);
  }
  R1(e,a,b,c,d,16); R1(d,e,a,b,c,17); R1(c,d,e,a,b,18); R1(b,c,d,e,a,19);
  R2(a,b,c,d,e,20); R2(e,a,b,c,d,21); R2(d,e,a,b,c,22); R2(c,d,e,a,b,23);
  R2(b,c,d,e,a,24); R2(a,b,c,d,e,25); R2(e,a,b,c,d,26); R2(d,e,a,b,c,27);
  R2(c,d,e,a,b,28); R2(b,c,d,e,a,29); R2(a,b,c,d,e,30); R2(e,a,b,c,d,31);
  R2(d,e,a,b,c,32); R2(c,d,e,a,b,33); R2(b,c,d,e,a,34); R2(a,b,c,d,e,35);
  R2(e,a,b,c,d,36); R2(d,e,a,b,c,37); R2(c,d,e,a,b,38); R2(b,c,d,e,a,39);
  R3(a,b,c,d,e,40); R3(e,a,b,c,d,41); R3(d,e,a,b,c,42); R3(c,d,e,a,b,43);
  R3(b,c,d,e,a,44); R3(a,b,c,d,e,45); R3(e,a,b,c,d,46); R3(d,e,a,b,c,47);
  R3(c,d,e,a,b,48); R3(b,c,d,e,a,49); R3(a,b,c,d,e,50); R3(e,a,b,c,d,51);
  R3(d,e,a,b,c,52); R3(c,d,e,a,b,53); R3(b,c,d,e,a,54); R3(a,b,c,d,e,55);
  R3(e,a,b,c,d,56); R3(d,e,a,b,c,57); R3(c,d,e,a,b,58); R3(b,c,d,e,a,59);
  R4(a,b,c,d,e,60); R4(e,a,b,c,d,61); R4(d,e,a,b,c,62); R4(c,d,e,a,b,63);
  R4(b,c,d,e,a,64); R4(a,b,c,d,e,65); R4(e,a,b,c,d,66); R4(d,e,a,b,c,67);
  R4(c,d,e,a,b,68); R4(b,c,d,e,a,69); R4(a,b,c,d,e,70); R4(e,a,b,c,d,71);
  R4(d,e,a,b,c,72); R4(c,d,e,a,b,73); R4(b,c,d,e,a,74); R4(a,b,c,d,e,75);
  R4(e,a,b,c,d,76); R4(d,e,a,b,c,77); R4(c,d,e,a,b,78); R4(b,c,d,e,a,79);

  /* Add the working vars back into context.state[] */
  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;
  state[4] += e;
}
#undef a
#undef b
#undef c
#undef d
#undef e
/*
 * SHA1Init - Initialize new context
 */
PH7_PRIVATE void SHA1Init(SHA1Context *context){
    /* SHA1 initialization constants */
    context->state[0] = 0x67452301;
    context->state[1] = 0xEFCDAB89;
    context->state[2] = 0x98BADCFE;
    context->state[3] = 0x10325476;
    context->state[4] = 0xC3D2E1F0;
    context->count[0] = context->count[1] = 0;
}
/*
 * Run your data through this.
 */
PH7_PRIVATE void SHA1Update(SHA1Context *context,const unsigned char *data,unsigned int len){
    unsigned int i, j;

    j = context->count[0];
    if ((context->count[0] += len << 3) < j)
	context->count[1] += (len>>29)+1;
    j = (j >> 3) & 63;
    if ((j + len) > 63) {
		(void)SyMemcpy(data,&context->buffer[j],  (i = 64-j));
	SHA1Transform(context->state, context->buffer);
          /* Ensure we only call SHA1Transform when at least 64 bytes remain. */
          for ( ; i + 64 <= len; i += 64)
	    SHA1Transform(context->state, &data[i]);
	j = 0;
    } else {
	i = 0;
    }
	(void)SyMemcpy(&data[i],&context->buffer[j],len - i);
}
/*
 * Add padding and return the message digest.
 */
PH7_PRIVATE void SHA1Final(SHA1Context *context, unsigned char digest[20]){
    unsigned int i;
    unsigned char finalcount[8];

    for (i = 0; i < 8; i++) {
	finalcount[i] = (unsigned char)((context->count[(i >= 4 ? 0 : 1)]
	 >> ((3-(i & 3)) * 8) ) & 255);	 /* Endian independent */
    }
    SHA1Update(context, (const unsigned char *)"\200", 1);
    while ((context->count[0] & 504) != 448)
	SHA1Update(context, (const unsigned char *)"\0", 1);
    SHA1Update(context, finalcount, 8);  /* Should cause a SHA1Transform() */

    if (digest) {
	for (i = 0; i < 20; i++)
	    digest[i] = (unsigned char)
		((context->state[i>>2] >> ((3-(i & 3)) * 8) ) & 255);
    }
}
#undef Rl0
#undef Rb0
#undef R1
#undef R2
#undef R3
#undef R4

PH7_PRIVATE sxi32 SySha1Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[20])
{
	SHA1Context sCtx;
	SHA1Init(&sCtx);
	SHA1Update(&sCtx,(const unsigned char *)pIn,nLen);
	SHA1Final(&sCtx,zDigest);
	return SXRET_OK;
}
/*
 * SHA-224 / SHA-256 (FIPS 180-4). One core transform; SHA-224 differs only in
 * the initial hash value (set by Init) and the truncated output length. All
 * byte<->word conversions are done explicitly so the code is endian-independent.
 */
#define SHA2_ROTR32(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
static const sxu32 SHA256_K[64] = {
	0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
	0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
	0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
	0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
	0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
	0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
	0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
	0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};
static void SHA256Transform(sxu32 state[8],const unsigned char block[64]){
	sxu32 w[64],a,b,c,d,e,f,g,h,t1,t2;
	int i;
	for( i = 0; i < 16; i++ ){
		w[i] = ((sxu32)block[i*4] << 24) | ((sxu32)block[i*4+1] << 16)
			 | ((sxu32)block[i*4+2] << 8) | ((sxu32)block[i*4+3]);
	}
	for( i = 16; i < 64; i++ ){
		sxu32 s0 = SHA2_ROTR32(w[i-15],7) ^ SHA2_ROTR32(w[i-15],18) ^ (w[i-15] >> 3);
		sxu32 s1 = SHA2_ROTR32(w[i-2],17) ^ SHA2_ROTR32(w[i-2],19) ^ (w[i-2] >> 10);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	a = state[0]; b = state[1]; c = state[2]; d = state[3];
	e = state[4]; f = state[5]; g = state[6]; h = state[7];
	for( i = 0; i < 64; i++ ){
		sxu32 S1 = SHA2_ROTR32(e,6) ^ SHA2_ROTR32(e,11) ^ SHA2_ROTR32(e,25);
		sxu32 ch = (e & f) ^ ((~e) & g);
		sxu32 S0 = SHA2_ROTR32(a,2) ^ SHA2_ROTR32(a,13) ^ SHA2_ROTR32(a,22);
		sxu32 maj = (a & b) ^ (a & c) ^ (b & c);
		t1 = h + S1 + ch + SHA256_K[i] + w[i];
		t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	state[0] += a; state[1] += b; state[2] += c; state[3] += d;
	state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}
PH7_PRIVATE void SHA256Init(SHA256Context *pCtx){
	pCtx->state[0] = 0x6a09e667; pCtx->state[1] = 0xbb67ae85;
	pCtx->state[2] = 0x3c6ef372; pCtx->state[3] = 0xa54ff53a;
	pCtx->state[4] = 0x510e527f; pCtx->state[5] = 0x9b05688c;
	pCtx->state[6] = 0x1f83d9ab; pCtx->state[7] = 0x5be0cd19;
	pCtx->nLen = 0; pCtx->nIndex = 0; pCtx->nDigestLen = 32;
}
PH7_PRIVATE void SHA224Init(SHA256Context *pCtx){
	pCtx->state[0] = 0xc1059ed8; pCtx->state[1] = 0x367cd507;
	pCtx->state[2] = 0x3070dd17; pCtx->state[3] = 0xf70e5939;
	pCtx->state[4] = 0xffc00b31; pCtx->state[5] = 0x68581511;
	pCtx->state[6] = 0x64f98fa7; pCtx->state[7] = 0xbefa4fa4;
	pCtx->nLen = 0; pCtx->nIndex = 0; pCtx->nDigestLen = 28;
}
PH7_PRIVATE void SHA256Update(SHA256Context *pCtx,const unsigned char *data,unsigned int len){
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 64 - pCtx->nIndex;
		if( n > len ){ n = len; }
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n; data += n; len -= n;
		if( pCtx->nIndex == 64 ){
			SHA256Transform(pCtx->state,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void SHA256Final(SHA256Context *pCtx,unsigned char *digest){
	sxu64 nBits = pCtx->nLen << 3;
	unsigned char c = 0x80;
	int i;
	SHA256Update(pCtx,&c,1);
	c = 0x00;
	while( pCtx->nIndex != 56 ){
		SHA256Update(pCtx,&c,1);
	}
	for( i = 7; i >= 0; i-- ){
		unsigned char b = (unsigned char)((nBits >> (i*8)) & 0xff);
		SHA256Update(pCtx,&b,1);
	}
	/* nIndex is now 0 (a final block was processed). Emit nDigestLen bytes. */
	for( i = 0; i < pCtx->nDigestLen; i++ ){
		digest[i] = (unsigned char)((pCtx->state[i>>2] >> ((3-(i&3))*8)) & 0xff);
	}
}
PH7_PRIVATE sxi32 SySha256Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[32]){
	SHA256Context sCtx;
	SHA256Init(&sCtx);
	SHA256Update(&sCtx,(const unsigned char *)pIn,nLen);
	SHA256Final(&sCtx,zDigest);
	return SXRET_OK;
}
/*
 * SHA-384 / SHA-512 (FIPS 180-4). Same structure as SHA-256 but with 64-bit
 * words, 80 rounds, a 128-byte block, and a 128-bit length field (the high 64
 * bits are always zero for realistic inputs).
 */
#define SHA2_ROTR64(x,n) (((x) >> (n)) | ((x) << (64 - (n))))
static const sxu64 SHA512_K[80] = {
	0x428a2f98d728ae22ULL,0x7137449123ef65cdULL,0xb5c0fbcfec4d3b2fULL,0xe9b5dba58189dbbcULL,
	0x3956c25bf348b538ULL,0x59f111f1b605d019ULL,0x923f82a4af194f9bULL,0xab1c5ed5da6d8118ULL,
	0xd807aa98a3030242ULL,0x12835b0145706fbeULL,0x243185be4ee4b28cULL,0x550c7dc3d5ffb4e2ULL,
	0x72be5d74f27b896fULL,0x80deb1fe3b1696b1ULL,0x9bdc06a725c71235ULL,0xc19bf174cf692694ULL,
	0xe49b69c19ef14ad2ULL,0xefbe4786384f25e3ULL,0x0fc19dc68b8cd5b5ULL,0x240ca1cc77ac9c65ULL,
	0x2de92c6f592b0275ULL,0x4a7484aa6ea6e483ULL,0x5cb0a9dcbd41fbd4ULL,0x76f988da831153b5ULL,
	0x983e5152ee66dfabULL,0xa831c66d2db43210ULL,0xb00327c898fb213fULL,0xbf597fc7beef0ee4ULL,
	0xc6e00bf33da88fc2ULL,0xd5a79147930aa725ULL,0x06ca6351e003826fULL,0x142929670a0e6e70ULL,
	0x27b70a8546d22ffcULL,0x2e1b21385c26c926ULL,0x4d2c6dfc5ac42aedULL,0x53380d139d95b3dfULL,
	0x650a73548baf63deULL,0x766a0abb3c77b2a8ULL,0x81c2c92e47edaee6ULL,0x92722c851482353bULL,
	0xa2bfe8a14cf10364ULL,0xa81a664bbc423001ULL,0xc24b8b70d0f89791ULL,0xc76c51a30654be30ULL,
	0xd192e819d6ef5218ULL,0xd69906245565a910ULL,0xf40e35855771202aULL,0x106aa07032bbd1b8ULL,
	0x19a4c116b8d2d0c8ULL,0x1e376c085141ab53ULL,0x2748774cdf8eeb99ULL,0x34b0bcb5e19b48a8ULL,
	0x391c0cb3c5c95a63ULL,0x4ed8aa4ae3418acbULL,0x5b9cca4f7763e373ULL,0x682e6ff3d6b2b8a3ULL,
	0x748f82ee5defb2fcULL,0x78a5636f43172f60ULL,0x84c87814a1f0ab72ULL,0x8cc702081a6439ecULL,
	0x90befffa23631e28ULL,0xa4506cebde82bde9ULL,0xbef9a3f7b2c67915ULL,0xc67178f2e372532bULL,
	0xca273eceea26619cULL,0xd186b8c721c0c207ULL,0xeada7dd6cde0eb1eULL,0xf57d4f7fee6ed178ULL,
	0x06f067aa72176fbaULL,0x0a637dc5a2c898a6ULL,0x113f9804bef90daeULL,0x1b710b35131c471bULL,
	0x28db77f523047d84ULL,0x32caab7b40c72493ULL,0x3c9ebe0a15c9bebcULL,0x431d67c49c100d4cULL,
	0x4cc5d4becb3e42b6ULL,0x597f299cfc657e2aULL,0x5fcb6fab3ad6faecULL,0x6c44198c4a475817ULL
};
static void SHA512Transform(sxu64 state[8],const unsigned char block[128]){
	sxu64 w[80],a,b,c,d,e,f,g,h,t1,t2;
	int i;
	for( i = 0; i < 16; i++ ){
		w[i] = ((sxu64)block[i*8] << 56) | ((sxu64)block[i*8+1] << 48)
			 | ((sxu64)block[i*8+2] << 40) | ((sxu64)block[i*8+3] << 32)
			 | ((sxu64)block[i*8+4] << 24) | ((sxu64)block[i*8+5] << 16)
			 | ((sxu64)block[i*8+6] << 8) | ((sxu64)block[i*8+7]);
	}
	for( i = 16; i < 80; i++ ){
		sxu64 s0 = SHA2_ROTR64(w[i-15],1) ^ SHA2_ROTR64(w[i-15],8) ^ (w[i-15] >> 7);
		sxu64 s1 = SHA2_ROTR64(w[i-2],19) ^ SHA2_ROTR64(w[i-2],61) ^ (w[i-2] >> 6);
		w[i] = w[i-16] + s0 + w[i-7] + s1;
	}
	a = state[0]; b = state[1]; c = state[2]; d = state[3];
	e = state[4]; f = state[5]; g = state[6]; h = state[7];
	for( i = 0; i < 80; i++ ){
		sxu64 S1 = SHA2_ROTR64(e,14) ^ SHA2_ROTR64(e,18) ^ SHA2_ROTR64(e,41);
		sxu64 ch = (e & f) ^ ((~e) & g);
		sxu64 S0 = SHA2_ROTR64(a,28) ^ SHA2_ROTR64(a,34) ^ SHA2_ROTR64(a,39);
		sxu64 maj = (a & b) ^ (a & c) ^ (b & c);
		t1 = h + S1 + ch + SHA512_K[i] + w[i];
		t2 = S0 + maj;
		h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
	}
	state[0] += a; state[1] += b; state[2] += c; state[3] += d;
	state[4] += e; state[5] += f; state[6] += g; state[7] += h;
}
PH7_PRIVATE void SHA512Init(SHA512Context *pCtx){
	pCtx->state[0] = 0x6a09e667f3bcc908ULL; pCtx->state[1] = 0xbb67ae8584caa73bULL;
	pCtx->state[2] = 0x3c6ef372fe94f82bULL; pCtx->state[3] = 0xa54ff53a5f1d36f1ULL;
	pCtx->state[4] = 0x510e527fade682d1ULL; pCtx->state[5] = 0x9b05688c2b3e6c1fULL;
	pCtx->state[6] = 0x1f83d9abfb41bd6bULL; pCtx->state[7] = 0x5be0cd19137e2179ULL;
	pCtx->nLen = 0; pCtx->nIndex = 0; pCtx->nDigestLen = 64;
}
PH7_PRIVATE void SHA384Init(SHA512Context *pCtx){
	pCtx->state[0] = 0xcbbb9d5dc1059ed8ULL; pCtx->state[1] = 0x629a292a367cd507ULL;
	pCtx->state[2] = 0x9159015a3070dd17ULL; pCtx->state[3] = 0x152fecd8f70e5939ULL;
	pCtx->state[4] = 0x67332667ffc00b31ULL; pCtx->state[5] = 0x8eb44a8768581511ULL;
	pCtx->state[6] = 0xdb0c2e0d64f98fa7ULL; pCtx->state[7] = 0x47b5481dbefa4fa4ULL;
	pCtx->nLen = 0; pCtx->nIndex = 0; pCtx->nDigestLen = 48;
}
PH7_PRIVATE void SHA512Update(SHA512Context *pCtx,const unsigned char *data,unsigned int len){
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 128 - pCtx->nIndex;
		if( n > len ){ n = len; }
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n; data += n; len -= n;
		if( pCtx->nIndex == 128 ){
			SHA512Transform(pCtx->state,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void SHA512Final(SHA512Context *pCtx,unsigned char *digest){
	sxu64 nBits = pCtx->nLen << 3;
	unsigned char c = 0x80;
	int i;
	SHA512Update(pCtx,&c,1);
	c = 0x00;
	while( pCtx->nIndex != 112 ){
		SHA512Update(pCtx,&c,1);
	}
	/* 128-bit length: the high 64 bits are zero for realistic input. */
	for( i = 0; i < 8; i++ ){
		SHA512Update(pCtx,&c,1);
	}
	for( i = 7; i >= 0; i-- ){
		unsigned char b = (unsigned char)((nBits >> (i*8)) & 0xff);
		SHA512Update(pCtx,&b,1);
	}
	for( i = 0; i < pCtx->nDigestLen; i++ ){
		digest[i] = (unsigned char)((pCtx->state[i>>3] >> ((7-(i&7))*8)) & 0xff);
	}
}
PH7_PRIVATE sxi32 SySha512Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[64]){
	SHA512Context sCtx;
	SHA512Init(&sCtx);
	SHA512Update(&sCtx,(const unsigned char *)pIn,nLen);
	SHA512Final(&sCtx,zDigest);
	return SXRET_OK;
}
#endif /* PH7_DISABLE_HASH_FUNC */
static const sxu32 crc32_table[] = {
	0x00000000, 0x77073096, 0xee0e612c, 0x990951ba,
	0x076dc419, 0x706af48f, 0xe963a535, 0x9e6495a3,
	0x0edb8832, 0x79dcb8a4, 0xe0d5e91e, 0x97d2d988,
	0x09b64c2b, 0x7eb17cbd, 0xe7b82d07, 0x90bf1d91,
	0x1db71064, 0x6ab020f2, 0xf3b97148, 0x84be41de,
	0x1adad47d, 0x6ddde4eb, 0xf4d4b551, 0x83d385c7,
	0x136c9856, 0x646ba8c0, 0xfd62f97a, 0x8a65c9ec,
	0x14015c4f, 0x63066cd9, 0xfa0f3d63, 0x8d080df5,
	0x3b6e20c8, 0x4c69105e, 0xd56041e4, 0xa2677172,
	0x3c03e4d1, 0x4b04d447, 0xd20d85fd, 0xa50ab56b,
	0x35b5a8fa, 0x42b2986c, 0xdbbbc9d6, 0xacbcf940,
	0x32d86ce3, 0x45df5c75, 0xdcd60dcf, 0xabd13d59,
	0x26d930ac, 0x51de003a, 0xc8d75180, 0xbfd06116,
	0x21b4f4b5, 0x56b3c423, 0xcfba9599, 0xb8bda50f,
	0x2802b89e, 0x5f058808, 0xc60cd9b2, 0xb10be924,
	0x2f6f7c87, 0x58684c11, 0xc1611dab, 0xb6662d3d,
	0x76dc4190, 0x01db7106, 0x98d220bc, 0xefd5102a,
	0x71b18589, 0x06b6b51f, 0x9fbfe4a5, 0xe8b8d433,
	0x7807c9a2, 0x0f00f934, 0x9609a88e, 0xe10e9818,
	0x7f6a0dbb, 0x086d3d2d, 0x91646c97, 0xe6635c01,
	0x6b6b51f4, 0x1c6c6162, 0x856530d8, 0xf262004e,
	0x6c0695ed, 0x1b01a57b, 0x8208f4c1, 0xf50fc457,
	0x65b0d9c6, 0x12b7e950, 0x8bbeb8ea, 0xfcb9887c,
	0x62dd1ddf, 0x15da2d49, 0x8cd37cf3, 0xfbd44c65,
	0x4db26158, 0x3ab551ce, 0xa3bc0074, 0xd4bb30e2,
	0x4adfa541, 0x3dd895d7, 0xa4d1c46d, 0xd3d6f4fb,
	0x4369e96a, 0x346ed9fc, 0xad678846, 0xda60b8d0,
	0x44042d73, 0x33031de5, 0xaa0a4c5f, 0xdd0d7cc9,
	0x5005713c, 0x270241aa, 0xbe0b1010, 0xc90c2086,
	0x5768b525, 0x206f85b3, 0xb966d409, 0xce61e49f,
	0x5edef90e, 0x29d9c998, 0xb0d09822, 0xc7d7a8b4,
	0x59b33d17, 0x2eb40d81, 0xb7bd5c3b, 0xc0ba6cad,
	0xedb88320, 0x9abfb3b6, 0x03b6e20c, 0x74b1d29a,
	0xead54739, 0x9dd277af, 0x04db2615, 0x73dc1683,
	0xe3630b12, 0x94643b84, 0x0d6d6a3e, 0x7a6a5aa8,
	0xe40ecf0b, 0x9309ff9d, 0x0a00ae27, 0x7d079eb1,
	0xf00f9344, 0x8708a3d2, 0x1e01f268, 0x6906c2fe,
	0xf762575d, 0x806567cb, 0x196c3671, 0x6e6b06e7,
	0xfed41b76, 0x89d32be0, 0x10da7a5a, 0x67dd4acc,
	0xf9b9df6f, 0x8ebeeff9, 0x17b7be43, 0x60b08ed5,
	0xd6d6a3e8, 0xa1d1937e, 0x38d8c2c4, 0x4fdff252,
	0xd1bb67f1, 0xa6bc5767, 0x3fb506dd, 0x48b2364b,
	0xd80d2bda, 0xaf0a1b4c, 0x36034af6, 0x41047a60,
	0xdf60efc3, 0xa867df55, 0x316e8eef, 0x4669be79,
	0xcb61b38c, 0xbc66831a, 0x256fd2a0, 0x5268e236,
	0xcc0c7795, 0xbb0b4703, 0x220216b9, 0x5505262f,
	0xc5ba3bbe, 0xb2bd0b28, 0x2bb45a92, 0x5cb36a04,
	0xc2d7ffa7, 0xb5d0cf31, 0x2cd99e8b, 0x5bdeae1d,
	0x9b64c2b0, 0xec63f226, 0x756aa39c, 0x026d930a,
	0x9c0906a9, 0xeb0e363f, 0x72076785, 0x05005713,
	0x95bf4a82, 0xe2b87a14, 0x7bb12bae, 0x0cb61b38,
	0x92d28e9b, 0xe5d5be0d, 0x7cdcefb7, 0x0bdbdf21,
	0x86d3d2d4, 0xf1d4e242, 0x68ddb3f8, 0x1fda836e,
	0x81be16cd, 0xf6b9265b, 0x6fb077e1, 0x18b74777,
	0x88085ae6, 0xff0f6a70, 0x66063bca, 0x11010b5c,
	0x8f659eff, 0xf862ae69, 0x616bffd3, 0x166ccf45,
	0xa00ae278, 0xd70dd2ee, 0x4e048354, 0x3903b3c2,
	0xa7672661, 0xd06016f7, 0x4969474d, 0x3e6e77db,
	0xaed16a4a, 0xd9d65adc, 0x40df0b66, 0x37d83bf0,
	0xa9bcae53, 0xdebb9ec5, 0x47b2cf7f, 0x30b5ffe9,
	0xbdbdf21c, 0xcabac28a, 0x53b39330, 0x24b4a3a6,
	0xbad03605, 0xcdd70693, 0x54de5729, 0x23d967bf,
	0xb3667a2e, 0xc4614ab8, 0x5d681b02, 0x2a6f2b94,
	0xb40bbe37, 0xc30c8ea1, 0x5a05df1b, 0x2d02ef8d,
};
#define CRC32C(c,d) (c = ( crc32_table[(c ^ (d)) & 0xFF] ^ (c>>8) ) )
static sxu32 SyCrc32Update(sxu32 crc32,const void *pSrc,sxu32 nLen)
{
	register unsigned char *zIn = (unsigned char *)pSrc;
	unsigned char *zEnd;
	if( zIn == 0 ){
		return crc32;
	}
	zEnd = &zIn[nLen];
	for(;;){
		if(zIn >= zEnd ){ break; } CRC32C(crc32,zIn[0]); zIn++;
		if(zIn >= zEnd ){ break; } CRC32C(crc32,zIn[0]); zIn++;
		if(zIn >= zEnd ){ break; } CRC32C(crc32,zIn[0]); zIn++;
		if(zIn >= zEnd ){ break; } CRC32C(crc32,zIn[0]); zIn++;
	}

	return crc32;
}
PH7_PRIVATE sxu32 SyCrc32(const void *pSrc,sxu32 nLen)
{
	return SyCrc32Update(SXU32_HIGH,pSrc,nLen);
}
#ifndef PH7_DISABLE_HASH_FUNC
/*
 * The checksum/short-hash family: crc32, crc32b, crc32c, adler32, the four FNV
 * variants and joaat. One accumulator each, one byte at a time, so a single
 * Update over a KIND serves them all.
 *
 * Two of the three CRCs run off a 16-entry NIBBLE table rather than the usual
 * 256-entry one: this engine already carries the reflected 256-entry table for
 * crc32b (SyCrc32 above, and crc32()), and two more of those would be 2 KB of
 * constants for algorithms a program reaches for on short strings. Two lookups
 * per byte instead of one is the trade.
 */
/* CRC-32/BZIP2 -- php's "crc32". MSB-first over the same polynomial crc32b
 * uses, no input/output reflection. Nibble table: the high nibble of the
 * register selects. */
static const sxu32 aCrc32Be[16] = {
	0x00000000, 0x04c11db7, 0x09823b6e, 0x0d4326d9,
	0x130476dc, 0x17c56b6b, 0x1a864db2, 0x1e475005,
	0x2608edb8, 0x22c9f00f, 0x2f8ad6d6, 0x2b4bcb61,
	0x350c9b64, 0x31cd86d3, 0x3c8ea00a, 0x384fbdbd,
};
/* CRC-32C (Castagnoli), reflected polynomial 0x82f63b78. */
static const sxu32 aCrc32c[16] = {
	0x00000000, 0x105ec76f, 0x20bd8ede, 0x30e349b1,
	0x417b1dbc, 0x5125dad3, 0x61c69362, 0x7198540d,
	0x82f63b78, 0x92a8fc17, 0xa24bb5a6, 0xb21572c9,
	0xc38d26c4, 0xd3d3e1ab, 0xe330a81a, 0xf36e6f75,
};
PH7_PRIVATE void SumInit(SumContext *pCtx,int nKind)
{
	pCtx->nKind = nKind;
	pCtx->nS1 = 0;
	pCtx->nPend = 0;
	switch( nKind ){
		case SUM_CRC32:
		case SUM_CRC32B:
		case SUM_CRC32C:
			pCtx->nS0 = 0xffffffff;
			break;
		case SUM_ADLER32:
			pCtx->nS0 = 1;  /* a */
			pCtx->nS1 = 0;  /* b */
			break;
		case SUM_FNV132:
		case SUM_FNV1A32:
			pCtx->nS0 = 0x811c9dc5;
			break;
		case SUM_FNV164:
		case SUM_FNV1A64:
			pCtx->nS0 = 0xcbf29ce484222325ULL;
			break;
		case SUM_JOAAT:
		default:
			pCtx->nS0 = 0;
			break;
	}
}
PH7_PRIVATE void SumUpdate(SumContext *pCtx,const unsigned char *data,unsigned int len)
{
	unsigned int i;
	sxu32 crc;
	sxu64 h;
	switch( pCtx->nKind ){
		case SUM_CRC32:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc ^= (sxu32)data[i] << 24;
				crc = (crc << 4) ^ aCrc32Be[(crc >> 28) & 0x0f];
				crc = (crc << 4) ^ aCrc32Be[(crc >> 28) & 0x0f];
			}
			pCtx->nS0 = crc;
			break;
		case SUM_CRC32B:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc = crc32_table[(crc ^ data[i]) & 0xff] ^ (crc >> 8);
			}
			pCtx->nS0 = crc;
			break;
		case SUM_CRC32C:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc ^= data[i];
				crc = (crc >> 4) ^ aCrc32c[crc & 0x0f];
				crc = (crc >> 4) ^ aCrc32c[crc & 0x0f];
			}
			pCtx->nS0 = crc;
			break;
		case SUM_ADLER32:
			/* Reduce every 5552 bytes -- the largest run that cannot overflow
			 * the 32-bit sums, so the modulo stays off the per-byte path. */
			for( i = 0 ; i < len ; ++i ){
				pCtx->nS0 += data[i];
				pCtx->nS1 += pCtx->nS0;
				if( ++pCtx->nPend >= 5552 ){
					pCtx->nS0 %= 65521;
					pCtx->nS1 %= 65521;
					pCtx->nPend = 0;
				}
			}
			break;
		case SUM_FNV132:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc = (sxu32)(crc * 0x01000193u);
				crc ^= data[i];
			}
			pCtx->nS0 = crc;
			break;
		case SUM_FNV1A32:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc ^= data[i];
				crc = (sxu32)(crc * 0x01000193u);
			}
			pCtx->nS0 = crc;
			break;
		case SUM_FNV164:
			h = pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				h *= 0x100000001b3ULL;
				h ^= data[i];
			}
			pCtx->nS0 = h;
			break;
		case SUM_FNV1A64:
			h = pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				h ^= data[i];
				h *= 0x100000001b3ULL;
			}
			pCtx->nS0 = h;
			break;
		case SUM_JOAAT:
		default:
			crc = (sxu32)pCtx->nS0;
			for( i = 0 ; i < len ; ++i ){
				crc += data[i];
				crc += crc << 10;
				crc ^= crc >> 6;
			}
			pCtx->nS0 = crc;
			break;
	}
}
PH7_PRIVATE void SumFinal(SumContext *pCtx,unsigned char *digest)
{
	sxu32 v;
	sxu64 h;
	int i;
	switch( pCtx->nKind ){
		case SUM_CRC32:
			/* php emits this one's register in the reverse byte order of every
			 * other checksum here: hash('crc32','123456789') is "181989fc"
			 * where the CRC-32/BZIP2 value is 0xfc891918. */
			v = (sxu32)(pCtx->nS0 ^ 0xffffffff);
			digest[0] = (unsigned char)(v & 0xff);
			digest[1] = (unsigned char)((v >> 8) & 0xff);
			digest[2] = (unsigned char)((v >> 16) & 0xff);
			digest[3] = (unsigned char)((v >> 24) & 0xff);
			break;
		case SUM_CRC32B:
		case SUM_CRC32C:
			v = (sxu32)(pCtx->nS0 ^ 0xffffffff);
			for( i = 0 ; i < 4 ; ++i ){
				digest[i] = (unsigned char)((v >> ((3-i)*8)) & 0xff);
			}
			break;
		case SUM_ADLER32:
			v = (sxu32)(((pCtx->nS1 % 65521) << 16) | (pCtx->nS0 % 65521));
			for( i = 0 ; i < 4 ; ++i ){
				digest[i] = (unsigned char)((v >> ((3-i)*8)) & 0xff);
			}
			break;
		case SUM_FNV164:
		case SUM_FNV1A64:
			h = pCtx->nS0;
			for( i = 0 ; i < 8 ; ++i ){
				digest[i] = (unsigned char)((h >> ((7-i)*8)) & 0xff);
			}
			break;
		case SUM_JOAAT:
			/* The avalanche belongs to the FINAL, not to the per-byte step. */
			v = (sxu32)pCtx->nS0;
			v += v << 3;
			v ^= v >> 11;
			v += v << 15;
			for( i = 0 ; i < 4 ; ++i ){
				digest[i] = (unsigned char)((v >> ((3-i)*8)) & 0xff);
			}
			break;
		case SUM_FNV132:
		case SUM_FNV1A32:
		default:
			/* the 32-bit FNV pair -- and the width every other 4-byte kind
			 * above has already been handled at */
			v = (sxu32)pCtx->nS0;
			for( i = 0 ; i < 4 ; ++i ){
				digest[i] = (unsigned char)((v >> ((3-i)*8)) & 0xff);
			}
			break;
	}
}
/*
 * MurmurHash3 and xxHash: the two SEEDED families. Both read their input as
 * little-endian words and both emit each finished word BIG-endian, which is
 * php's rendering rather than the algorithms' own.
 *
 * Both are block algorithms, so the context keeps whatever a chunked feed
 * leaves over -- a digest may not depend on how the bytes were split, and
 * hash_update() exists precisely to split them.
 */
#define SX_ROTL32(x,r) (((sxu32)(x) << (r)) | ((sxu32)(x) >> (32 - (r))))
#define SX_ROTL64(x,r) (((sxu64)(x) << (r)) | ((sxu64)(x) >> (64 - (r))))
static sxu32 SxGet32Le(const unsigned char *z)
{
	return (sxu32)z[0] | ((sxu32)z[1] << 8) | ((sxu32)z[2] << 16) | ((sxu32)z[3] << 24);
}
static sxu64 SxGet64Le(const unsigned char *z)
{
	return (sxu64)SxGet32Le(z) | ((sxu64)SxGet32Le(&z[4]) << 32);
}
static void SxPut32Be(unsigned char *z,sxu32 v)
{
	z[0] = (unsigned char)((v >> 24) & 0xff);
	z[1] = (unsigned char)((v >> 16) & 0xff);
	z[2] = (unsigned char)((v >> 8) & 0xff);
	z[3] = (unsigned char)(v & 0xff);
}
static void SxPut64Be(unsigned char *z,sxu64 v)
{
	SxPut32Be(z,(sxu32)(v >> 32));
	SxPut32Be(&z[4],(sxu32)(v & 0xffffffffu));
}
static sxu32 SxFmix32(sxu32 h)
{
	h ^= h >> 16;
	h *= 0x85ebca6bu;
	h ^= h >> 13;
	h *= 0xc2b2ae35u;
	h ^= h >> 16;
	return h;
}
static sxu64 SxFmix64(sxu64 k)
{
	k ^= k >> 33;
	k *= 0xff51afd7ed558ccdULL;
	k ^= k >> 33;
	k *= 0xc4ceb9fe1a85ec53ULL;
	k ^= k >> 33;
	return k;
}
#define MUR_C1 0xcc9e2d51u
#define MUR_C2 0x1b873593u
/* Mix one complete block into the lanes. */
static void MurmurBlock(MurmurContext *pCtx,const unsigned char *z)
{
	sxu32 k1,k2,k3,k4;
	sxu64 j1,j2;
	switch( pCtx->nKind ){
		case MUR_3A:
			k1 = SxGet32Le(z);
			k1 *= MUR_C1; k1 = SX_ROTL32(k1,15); k1 *= MUR_C2;
			pCtx->h32[0] ^= k1;
			pCtx->h32[0] = SX_ROTL32(pCtx->h32[0],13);
			pCtx->h32[0] = pCtx->h32[0] * 5 + 0xe6546b64u;
			break;
		case MUR_3C:
			k1 = SxGet32Le(z);      k2 = SxGet32Le(&z[4]);
			k3 = SxGet32Le(&z[8]);  k4 = SxGet32Le(&z[12]);
			k1 *= 0x239b961bu; k1 = SX_ROTL32(k1,15); k1 *= 0xab0e9789u; pCtx->h32[0] ^= k1;
			pCtx->h32[0] = SX_ROTL32(pCtx->h32[0],19); pCtx->h32[0] += pCtx->h32[1];
			pCtx->h32[0] = pCtx->h32[0] * 5 + 0x561ccd1bu;
			k2 *= 0xab0e9789u; k2 = SX_ROTL32(k2,16); k2 *= 0x38b34ae5u; pCtx->h32[1] ^= k2;
			pCtx->h32[1] = SX_ROTL32(pCtx->h32[1],17); pCtx->h32[1] += pCtx->h32[2];
			pCtx->h32[1] = pCtx->h32[1] * 5 + 0x0bcaa747u;
			k3 *= 0x38b34ae5u; k3 = SX_ROTL32(k3,17); k3 *= 0xa1e38b93u; pCtx->h32[2] ^= k3;
			pCtx->h32[2] = SX_ROTL32(pCtx->h32[2],15); pCtx->h32[2] += pCtx->h32[3];
			pCtx->h32[2] = pCtx->h32[2] * 5 + 0x96cd1c35u;
			k4 *= 0xa1e38b93u; k4 = SX_ROTL32(k4,18); k4 *= 0x239b961bu; pCtx->h32[3] ^= k4;
			pCtx->h32[3] = SX_ROTL32(pCtx->h32[3],13); pCtx->h32[3] += pCtx->h32[0];
			pCtx->h32[3] = pCtx->h32[3] * 5 + 0x32ac3b17u;
			break;
		default: /* MUR_3F */
			j1 = SxGet64Le(z); j2 = SxGet64Le(&z[8]);
			j1 *= 0x87c37b91114253d5ULL; j1 = SX_ROTL64(j1,31); j1 *= 0x4cf5ad432745937fULL;
			pCtx->h64[0] ^= j1;
			pCtx->h64[0] = SX_ROTL64(pCtx->h64[0],27); pCtx->h64[0] += pCtx->h64[1];
			pCtx->h64[0] = pCtx->h64[0] * 5 + 0x52dce729ULL;
			j2 *= 0x4cf5ad432745937fULL; j2 = SX_ROTL64(j2,33); j2 *= 0x87c37b91114253d5ULL;
			pCtx->h64[1] ^= j2;
			pCtx->h64[1] = SX_ROTL64(pCtx->h64[1],31); pCtx->h64[1] += pCtx->h64[0];
			pCtx->h64[1] = pCtx->h64[1] * 5 + 0x38495ab5ULL;
			break;
	}
}
static sxu32 MurmurBlockLen(int nKind)
{
	return nKind == MUR_3A ? 4 : 16;
}
PH7_PRIVATE void MurmurInit(MurmurContext *pCtx,int nKind,sxu64 nSeed)
{
	int i;
	pCtx->nKind = nKind;
	pCtx->nLen = 0;
	pCtx->nBlock = 0;
	/* php seeds murmur3a/murmur3c from the low 32 bits and murmur3f from all
	 * 64, so the same $options['seed'] means two different things. */
	for( i = 0 ; i < 4 ; ++i ){
		pCtx->h32[i] = (sxu32)nSeed;
	}
	pCtx->h64[0] = pCtx->h64[1] = nSeed;
	SyZero(pCtx->zBlock,sizeof(pCtx->zBlock));
}
PH7_PRIVATE void MurmurUpdate(MurmurContext *pCtx,const unsigned char *data,unsigned int len)
{
	sxu32 nBlk = MurmurBlockLen(pCtx->nKind);
	pCtx->nLen += len;
	if( pCtx->nBlock > 0 ){
		sxu32 n = nBlk - pCtx->nBlock;
		if( len < n ){
			SyMemcpy(data,&pCtx->zBlock[pCtx->nBlock],len);
			pCtx->nBlock += len;
			return;
		}
		SyMemcpy(data,&pCtx->zBlock[pCtx->nBlock],n);
		MurmurBlock(pCtx,pCtx->zBlock);
		pCtx->nBlock = 0;
		data += n;
		len -= n;
	}
	while( len >= nBlk ){
		MurmurBlock(pCtx,data);
		data += nBlk;
		len -= nBlk;
	}
	if( len > 0 ){
		SyMemcpy(data,pCtx->zBlock,len);
		pCtx->nBlock = len;
	}
}
PH7_PRIVATE void MurmurFinal(MurmurContext *pCtx,unsigned char *digest)
{
	const unsigned char *t = pCtx->zBlock;
	sxu32 n = pCtx->nBlock;
	sxu32 k1 = 0,k2 = 0,k3 = 0,k4 = 0;
	sxu64 j1 = 0,j2 = 0;
	sxu32 h1,h2,h3,h4;
	sxu64 g1,g2;
	switch( pCtx->nKind ){
		case MUR_3A:
			if( n > 2 ){ k1 ^= (sxu32)t[2] << 16; }
			if( n > 1 ){ k1 ^= (sxu32)t[1] << 8; }
			if( n > 0 ){
				k1 ^= (sxu32)t[0];
				k1 *= MUR_C1; k1 = SX_ROTL32(k1,15); k1 *= MUR_C2;
				pCtx->h32[0] ^= k1;
			}
			h1 = pCtx->h32[0] ^ (sxu32)pCtx->nLen;
			SxPut32Be(digest,SxFmix32(h1));
			break;
		case MUR_3C:
			if( n > 14 ){ k4 ^= (sxu32)t[14] << 16; }
			if( n > 13 ){ k4 ^= (sxu32)t[13] << 8; }
			if( n > 12 ){
				k4 ^= (sxu32)t[12];
				k4 *= 0xa1e38b93u; k4 = SX_ROTL32(k4,18); k4 *= 0x239b961bu; pCtx->h32[3] ^= k4;
			}
			if( n > 11 ){ k3 ^= (sxu32)t[11] << 24; }
			if( n > 10 ){ k3 ^= (sxu32)t[10] << 16; }
			if( n > 9 ){ k3 ^= (sxu32)t[9] << 8; }
			if( n > 8 ){
				k3 ^= (sxu32)t[8];
				k3 *= 0x38b34ae5u; k3 = SX_ROTL32(k3,17); k3 *= 0xa1e38b93u; pCtx->h32[2] ^= k3;
			}
			if( n > 7 ){ k2 ^= (sxu32)t[7] << 24; }
			if( n > 6 ){ k2 ^= (sxu32)t[6] << 16; }
			if( n > 5 ){ k2 ^= (sxu32)t[5] << 8; }
			if( n > 4 ){
				k2 ^= (sxu32)t[4];
				k2 *= 0xab0e9789u; k2 = SX_ROTL32(k2,16); k2 *= 0x38b34ae5u; pCtx->h32[1] ^= k2;
			}
			if( n > 3 ){ k1 ^= (sxu32)t[3] << 24; }
			if( n > 2 ){ k1 ^= (sxu32)t[2] << 16; }
			if( n > 1 ){ k1 ^= (sxu32)t[1] << 8; }
			if( n > 0 ){
				k1 ^= (sxu32)t[0];
				k1 *= 0x239b961bu; k1 = SX_ROTL32(k1,15); k1 *= 0xab0e9789u; pCtx->h32[0] ^= k1;
			}
			h1 = pCtx->h32[0] ^ (sxu32)pCtx->nLen;
			h2 = pCtx->h32[1] ^ (sxu32)pCtx->nLen;
			h3 = pCtx->h32[2] ^ (sxu32)pCtx->nLen;
			h4 = pCtx->h32[3] ^ (sxu32)pCtx->nLen;
			h1 += h2; h1 += h3; h1 += h4;
			h2 += h1; h3 += h1; h4 += h1;
			h1 = SxFmix32(h1); h2 = SxFmix32(h2); h3 = SxFmix32(h3); h4 = SxFmix32(h4);
			h1 += h2; h1 += h3; h1 += h4;
			h2 += h1; h3 += h1; h4 += h1;
			SxPut32Be(digest,h1);
			SxPut32Be(&digest[4],h2);
			SxPut32Be(&digest[8],h3);
			SxPut32Be(&digest[12],h4);
			break;
		default: /* MUR_3F */
			if( n > 14 ){ j2 ^= (sxu64)t[14] << 48; }
			if( n > 13 ){ j2 ^= (sxu64)t[13] << 40; }
			if( n > 12 ){ j2 ^= (sxu64)t[12] << 32; }
			if( n > 11 ){ j2 ^= (sxu64)t[11] << 24; }
			if( n > 10 ){ j2 ^= (sxu64)t[10] << 16; }
			if( n > 9 ){ j2 ^= (sxu64)t[9] << 8; }
			if( n > 8 ){
				j2 ^= (sxu64)t[8];
				j2 *= 0x4cf5ad432745937fULL; j2 = SX_ROTL64(j2,33);
				j2 *= 0x87c37b91114253d5ULL; pCtx->h64[1] ^= j2;
			}
			if( n > 7 ){ j1 ^= (sxu64)t[7] << 56; }
			if( n > 6 ){ j1 ^= (sxu64)t[6] << 48; }
			if( n > 5 ){ j1 ^= (sxu64)t[5] << 40; }
			if( n > 4 ){ j1 ^= (sxu64)t[4] << 32; }
			if( n > 3 ){ j1 ^= (sxu64)t[3] << 24; }
			if( n > 2 ){ j1 ^= (sxu64)t[2] << 16; }
			if( n > 1 ){ j1 ^= (sxu64)t[1] << 8; }
			if( n > 0 ){
				j1 ^= (sxu64)t[0];
				j1 *= 0x87c37b91114253d5ULL; j1 = SX_ROTL64(j1,31);
				j1 *= 0x4cf5ad432745937fULL; pCtx->h64[0] ^= j1;
			}
			g1 = pCtx->h64[0] ^ pCtx->nLen;
			g2 = pCtx->h64[1] ^ pCtx->nLen;
			g1 += g2; g2 += g1;
			g1 = SxFmix64(g1); g2 = SxFmix64(g2);
			g1 += g2; g2 += g1;
			SxPut64Be(digest,g1);
			SxPut64Be(&digest[8],g2);
			break;
	}
}
#define XXH32_P1 0x9e3779b1u
#define XXH32_P2 0x85ebca77u
#define XXH32_P3 0xc2b2ae3du
#define XXH32_P4 0x27d4eb2fu
#define XXH32_P5 0x165667b1u
#define XXH64_P1 0x9e3779b185ebca87ULL
#define XXH64_P2 0xc2b2ae3d27d4eb4fULL
#define XXH64_P3 0x165667b19e3779f9ULL
#define XXH64_P4 0x85ebca77c2b2ae63ULL
#define XXH64_P5 0x27d4eb2f165667c5ULL
static sxu32 Xxh32Round(sxu32 acc,sxu32 in)
{
	acc += in * XXH32_P2;
	acc = SX_ROTL32(acc,13);
	acc *= XXH32_P1;
	return acc;
}
static sxu64 Xxh64Round(sxu64 acc,sxu64 in)
{
	acc += in * XXH64_P2;
	acc = SX_ROTL64(acc,31);
	acc *= XXH64_P1;
	return acc;
}
static sxu32 XxhBlockLen(int nKind)
{
	return nKind == XXH_32 ? 16 : 32;
}
PH7_PRIVATE void XxhInit(XxhContext *pCtx,int nKind,sxu64 nSeed)
{
	pCtx->nKind = nKind;
	pCtx->nSeed = nKind == XXH_32 ? (sxu64)(sxu32)nSeed : nSeed;
	pCtx->nLen = 0;
	pCtx->nBlock = 0;
	if( nKind == XXH_32 ){
		sxu32 s = (sxu32)pCtx->nSeed;
		pCtx->v[0] = (sxu32)(s + XXH32_P1 + XXH32_P2);
		pCtx->v[1] = (sxu32)(s + XXH32_P2);
		pCtx->v[2] = s;
		pCtx->v[3] = (sxu32)(s - XXH32_P1);
	}else{
		pCtx->v[0] = nSeed + XXH64_P1 + XXH64_P2;
		pCtx->v[1] = nSeed + XXH64_P2;
		pCtx->v[2] = nSeed;
		pCtx->v[3] = nSeed - XXH64_P1;
	}
	SyZero(pCtx->zBlock,sizeof(pCtx->zBlock));
}
static void XxhBlock(XxhContext *pCtx,const unsigned char *z)
{
	int i;
	if( pCtx->nKind == XXH_32 ){
		for( i = 0 ; i < 4 ; ++i ){
			pCtx->v[i] = Xxh32Round((sxu32)pCtx->v[i],SxGet32Le(&z[i*4]));
		}
	}else{
		for( i = 0 ; i < 4 ; ++i ){
			pCtx->v[i] = Xxh64Round(pCtx->v[i],SxGet64Le(&z[i*8]));
		}
	}
}
PH7_PRIVATE void XxhUpdate(XxhContext *pCtx,const unsigned char *data,unsigned int len)
{
	sxu32 nBlk = XxhBlockLen(pCtx->nKind);
	pCtx->nLen += len;
	if( pCtx->nBlock > 0 ){
		sxu32 n = nBlk - pCtx->nBlock;
		if( len < n ){
			SyMemcpy(data,&pCtx->zBlock[pCtx->nBlock],len);
			pCtx->nBlock += len;
			return;
		}
		SyMemcpy(data,&pCtx->zBlock[pCtx->nBlock],n);
		XxhBlock(pCtx,pCtx->zBlock);
		pCtx->nBlock = 0;
		data += n;
		len -= n;
	}
	while( len >= nBlk ){
		XxhBlock(pCtx,data);
		data += nBlk;
		len -= nBlk;
	}
	if( len > 0 ){
		SyMemcpy(data,pCtx->zBlock,len);
		pCtx->nBlock = len;
	}
}
PH7_PRIVATE void XxhFinal(XxhContext *pCtx,unsigned char *digest)
{
	const unsigned char *t = pCtx->zBlock;
	sxu32 n = pCtx->nBlock;
	if( pCtx->nKind == XXH_32 ){
		sxu32 h;
		/* Below one whole block the accumulators were never fed, so the seed
		 * itself opens the tail. */
		if( pCtx->nLen >= 16 ){
			h = SX_ROTL32((sxu32)pCtx->v[0],1) + SX_ROTL32((sxu32)pCtx->v[1],7)
				+ SX_ROTL32((sxu32)pCtx->v[2],12) + SX_ROTL32((sxu32)pCtx->v[3],18);
		}else{
			h = (sxu32)pCtx->nSeed + XXH32_P5;
		}
		h += (sxu32)pCtx->nLen;
		while( n >= 4 ){
			h += SxGet32Le(t) * XXH32_P3;
			h = SX_ROTL32(h,17) * XXH32_P4;
			t += 4;
			n -= 4;
		}
		while( n > 0 ){
			h += (sxu32)t[0] * XXH32_P5;
			h = SX_ROTL32(h,11) * XXH32_P1;
			t++;
			n--;
		}
		h ^= h >> 15;
		h *= XXH32_P2;
		h ^= h >> 13;
		h *= XXH32_P3;
		h ^= h >> 16;
		SxPut32Be(digest,h);
	}else{
		sxu64 h;
		int i;
		if( pCtx->nLen >= 32 ){
			h = SX_ROTL64(pCtx->v[0],1) + SX_ROTL64(pCtx->v[1],7)
				+ SX_ROTL64(pCtx->v[2],12) + SX_ROTL64(pCtx->v[3],18);
			for( i = 0 ; i < 4 ; ++i ){
				h ^= Xxh64Round(0,pCtx->v[i]);
				h = h * XXH64_P1 + XXH64_P4;
			}
		}else{
			h = pCtx->nSeed + XXH64_P5;
		}
		h += pCtx->nLen;
		while( n >= 8 ){
			h ^= Xxh64Round(0,SxGet64Le(t));
			h = SX_ROTL64(h,27) * XXH64_P1 + XXH64_P4;
			t += 8;
			n -= 8;
		}
		if( n >= 4 ){
			h ^= (sxu64)SxGet32Le(t) * XXH64_P1;
			h = SX_ROTL64(h,23) * XXH64_P2 + XXH64_P3;
			t += 4;
			n -= 4;
		}
		while( n > 0 ){
			h ^= (sxu64)t[0] * XXH64_P5;
			h = SX_ROTL64(h,11) * XXH64_P1;
			t++;
			n--;
		}
		h ^= h >> 33;
		h *= XXH64_P2;
		h ^= h >> 29;
		h *= XXH64_P3;
		h ^= h >> 32;
		SxPut64Be(digest,h);
	}
}
/*
 * The cryptographic digests php registers that the SHA-2 four and md5/sha1 do
 * not cover: MD4, MD2, the two TRUNCATED SHA-512 variants, SHA-3 and the
 * RIPEMD quartet. Every one of them is a block algorithm with its own block
 * size, so each keeps the partial block a chunked feed leaves behind.
 */
/* SHA-512/224 and SHA-512/256 are SHA-512 with a different initial hash value
 * and a truncated output -- FIPS 180-4 gives them their own IVs precisely so
 * that a truncated SHA-512 is not a prefix of the full one. */
PH7_PRIVATE void SHA512_224Init(SHA512Context *pCtx)
{
	pCtx->state[0] = 0x8c3d37c819544da2ULL;
	pCtx->state[1] = 0x73e1996689dcd4d6ULL;
	pCtx->state[2] = 0x1dfab7ae32ff9c82ULL;
	pCtx->state[3] = 0x679dd514582f9fcfULL;
	pCtx->state[4] = 0x0f6d2b697bd44da8ULL;
	pCtx->state[5] = 0x77e36f7304c48942ULL;
	pCtx->state[6] = 0x3f9d85a86a1d36c8ULL;
	pCtx->state[7] = 0x1112e6ad91d692a1ULL;
	pCtx->nLen = 0;
	pCtx->nIndex = 0;
	pCtx->nDigestLen = 28;
}
PH7_PRIVATE void SHA512_256Init(SHA512Context *pCtx)
{
	pCtx->state[0] = 0x22312194fc2bf72cULL;
	pCtx->state[1] = 0x9f555fa3c84c64c2ULL;
	pCtx->state[2] = 0x2393b86b6f53b151ULL;
	pCtx->state[3] = 0x963877195940eabdULL;
	pCtx->state[4] = 0x96283ee2a88effe3ULL;
	pCtx->state[5] = 0xbe5e1e2553863992ULL;
	pCtx->state[6] = 0x2b0199fc2c85b8aaULL;
	pCtx->state[7] = 0x0eb72ddc81c52ca2ULL;
	pCtx->nLen = 0;
	pCtx->nIndex = 0;
	pCtx->nDigestLen = 32;
}
/*
 * MD4 (RFC 1320). Three rounds over a 64-byte little-endian block.
 */
#define MD4_F(x,y,z) (((x) & (y)) | (~(x) & (z)))
#define MD4_G(x,y,z) (((x) & (y)) | ((x) & (z)) | ((y) & (z)))
#define MD4_H(x,y,z) ((x) ^ (y) ^ (z))
static void MD4Transform(sxu32 state[4],const unsigned char block[64])
{
	static const int aOrd2[16] = { 0,4,8,12,1,5,9,13,2,6,10,14,3,7,11,15 };
	static const int aOrd3[16] = { 0,8,4,12,2,10,6,14,1,9,5,13,3,11,7,15 };
	static const int aRot1[4] = { 3,7,11,19 };
	static const int aRot2[4] = { 3,5,9,13 };
	static const int aRot3[4] = { 3,9,11,15 };
	sxu32 X[16],a,b,c,d,t;
	int i;
	for( i = 0 ; i < 16 ; ++i ){
		X[i] = SxGet32Le(&block[i*4]);
	}
	a = state[0]; b = state[1]; c = state[2]; d = state[3];
	for( i = 0 ; i < 16 ; ++i ){
		t = a + MD4_F(b,c,d) + X[i];
		a = d; d = c; c = b;
		b = SX_ROTL32(t,aRot1[i & 3]);
	}
	for( i = 0 ; i < 16 ; ++i ){
		t = a + MD4_G(b,c,d) + X[aOrd2[i]] + 0x5a827999u;
		a = d; d = c; c = b;
		b = SX_ROTL32(t,aRot2[i & 3]);
	}
	for( i = 0 ; i < 16 ; ++i ){
		t = a + MD4_H(b,c,d) + X[aOrd3[i]] + 0x6ed9eba1u;
		a = d; d = c; c = b;
		b = SX_ROTL32(t,aRot3[i & 3]);
	}
	state[0] += a; state[1] += b; state[2] += c; state[3] += d;
}
PH7_PRIVATE void MD4Init(MD4Context *pCtx)
{
	pCtx->state[0] = 0x67452301u;
	pCtx->state[1] = 0xefcdab89u;
	pCtx->state[2] = 0x98badcfeu;
	pCtx->state[3] = 0x10325476u;
	pCtx->nLen = 0;
	pCtx->nIndex = 0;
	SyZero(pCtx->buffer,sizeof(pCtx->buffer));
}
PH7_PRIVATE void MD4Update(MD4Context *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	if( pCtx->nIndex > 0 ){
		sxu32 n = 64 - pCtx->nIndex;
		if( len < n ){
			SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],len);
			pCtx->nIndex += len;
			return;
		}
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		MD4Transform(pCtx->state,pCtx->buffer);
		pCtx->nIndex = 0;
		data += n;
		len -= n;
	}
	while( len >= 64 ){
		MD4Transform(pCtx->state,data);
		data += 64;
		len -= 64;
	}
	if( len > 0 ){
		SyMemcpy(data,pCtx->buffer,len);
		pCtx->nIndex = len;
	}
}
PH7_PRIVATE void MD4Final(MD4Context *pCtx,unsigned char *digest)
{
	unsigned char zPad[72];
	sxu64 nBits = pCtx->nLen * 8;
	sxu32 nPad;
	int i;
	SyZero(zPad,sizeof(zPad));
	zPad[0] = 0x80;
	nPad = (pCtx->nIndex < 56) ? (56 - pCtx->nIndex) : (120 - pCtx->nIndex);
	for( i = 0 ; i < 8 ; ++i ){
		zPad[nPad+i] = (unsigned char)((nBits >> (i*8)) & 0xff);
	}
	MD4Update(pCtx,zPad,nPad+8);
	for( i = 0 ; i < 4 ; ++i ){
		digest[i*4]   = (unsigned char)(pCtx->state[i] & 0xff);
		digest[i*4+1] = (unsigned char)((pCtx->state[i] >> 8) & 0xff);
		digest[i*4+2] = (unsigned char)((pCtx->state[i] >> 16) & 0xff);
		digest[i*4+3] = (unsigned char)((pCtx->state[i] >> 24) & 0xff);
	}
}
/*
 * MD2 (RFC 1319). A 16-byte block, a 48-byte permutation buffer and a checksum
 * chained through one byte (nL) across every block -- Final appends that
 * checksum as a final block, and it must not check-sum itself.
 */
static const unsigned char aMd2S[256] = {
	 41,  46,  67, 201, 162, 216, 124,   1,  61,  54,  84, 161, 236, 240,   6,  19,
	 98, 167,   5, 243, 192, 199, 115, 140, 152, 147,  43, 217, 188,  76, 130, 202,
	 30, 155,  87,  60, 253, 212, 224,  22, 103,  66, 111,  24, 138,  23, 229,  18,
	190,  78, 196, 214, 218, 158, 222,  73, 160, 251, 245, 142, 187,  47, 238, 122,
	169, 104, 121, 145,  21, 178,   7,  63, 148, 194,  16, 137,  11,  34,  95,  33,
	128, 127,  93, 154,  90, 144,  50,  39,  53,  62, 204, 231, 191, 247, 151,   3,
	255,  25,  48, 179,  72, 165, 181, 209, 215,  94, 146,  42, 172,  86, 170, 198,
	 79, 184,  56, 210, 150, 164, 125, 182, 118, 252, 107, 226, 156, 116,   4, 241,
	 69, 157, 112,  89, 100, 113, 135,  32, 134,  91, 207, 101, 230,  45, 168,   2,
	 27,  96,  37, 173, 174, 176, 185, 246,  28,  70,  97, 105,  52,  64, 126,  15,
	 85,  71, 163,  35, 221,  81, 175,  58, 195,  92, 249, 206, 186, 197, 234,  38,
	 44,  83,  13, 110, 133,  40, 132,   9, 211, 223, 205, 244,  65, 129,  77,  82,
	106, 220,  55, 200, 108, 193, 171, 250,  36, 225, 123,   8,  12, 189, 177,  74,
	120, 136, 149, 139, 227,  99, 232, 109, 233, 203, 213, 254,  59,   0,  29,  57,
	242, 239, 183,  14, 102,  88, 208, 228, 166, 119, 114, 248, 235, 117,  75,  10,
	 49,  68,  80, 180, 143, 237,  31,  26, 219, 153, 141,  51, 159,  17, 131,  20,
};
static void MD2Transform(MD2Context *pCtx,const unsigned char block[16],int bChecksum)
{
	unsigned char t;
	int j,k;
	if( bChecksum ){
		for( j = 0 ; j < 16 ; ++j ){
			pCtx->C[j] ^= aMd2S[block[j] ^ pCtx->nL];
			pCtx->nL = pCtx->C[j];
		}
	}
	for( j = 0 ; j < 16 ; ++j ){
		pCtx->X[16+j] = block[j];
		pCtx->X[32+j] = (unsigned char)(pCtx->X[16+j] ^ pCtx->X[j]);
	}
	t = 0;
	for( j = 0 ; j < 18 ; ++j ){
		for( k = 0 ; k < 48 ; ++k ){
			pCtx->X[k] ^= aMd2S[t];
			t = pCtx->X[k];
		}
		t = (unsigned char)((t + j) & 0xff);
	}
}
PH7_PRIVATE void MD2Init(MD2Context *pCtx)
{
	SyZero(pCtx->X,sizeof(pCtx->X));
	SyZero(pCtx->C,sizeof(pCtx->C));
	SyZero(pCtx->buffer,sizeof(pCtx->buffer));
	pCtx->nIndex = 0;
	pCtx->nL = 0;
}
PH7_PRIVATE void MD2Update(MD2Context *pCtx,const unsigned char *data,unsigned int len)
{
	if( pCtx->nIndex > 0 ){
		sxu32 n = 16 - pCtx->nIndex;
		if( len < n ){
			SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],len);
			pCtx->nIndex += len;
			return;
		}
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		MD2Transform(pCtx,pCtx->buffer,TRUE);
		pCtx->nIndex = 0;
		data += n;
		len -= n;
	}
	while( len >= 16 ){
		MD2Transform(pCtx,data,TRUE);
		data += 16;
		len -= 16;
	}
	if( len > 0 ){
		SyMemcpy(data,pCtx->buffer,len);
		pCtx->nIndex = len;
	}
}
PH7_PRIVATE void MD2Final(MD2Context *pCtx,unsigned char *digest)
{
	unsigned char zPad[16];
	unsigned char nRem = (unsigned char)(16 - pCtx->nIndex);
	int i;
	/* php's own padding: (16 - used) bytes each holding that count, which is
	 * a whole extra block when the message already ends on a boundary. */
	for( i = 0 ; i < (int)nRem ; ++i ){
		zPad[i] = nRem;
	}
	MD2Update(pCtx,zPad,nRem);
	/* the checksum is the last block, and is NOT itself check-summed */
	MD2Transform(pCtx,pCtx->C,FALSE);
	SyMemcpy(pCtx->X,digest,16);
}
/*
 * SHA-3, i.e. Keccak-f[1600] with the SHA-3 domain separator (0x06). The four
 * digest lengths are one algorithm at four RATES.
 */
static const sxu64 aKeccakRc[24] = {
	0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL,
	0x8000000080008000ULL, 0x000000000000808bULL, 0x0000000080000001ULL,
	0x8000000080008081ULL, 0x8000000000008009ULL, 0x000000000000008aULL,
	0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
	0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL,
	0x8000000000008003ULL, 0x8000000000008002ULL, 0x8000000000000080ULL,
	0x000000000000800aULL, 0x800000008000000aULL, 0x8000000080008081ULL,
	0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL,
};
static const int aKeccakRot[25] = {
	 0,  1, 62, 28, 27,
	36, 44,  6, 55, 20,
	 3, 10, 43, 25, 39,
	41, 45, 15, 21,  8,
	18,  2, 61, 56, 14,
};
static void KeccakF1600(sxu64 A[25])
{
	sxu64 C[5],D[5],B[25];
	int x,y,i;
	for( i = 0 ; i < 24 ; ++i ){
		for( x = 0 ; x < 5 ; ++x ){
			C[x] = A[x] ^ A[x+5] ^ A[x+10] ^ A[x+15] ^ A[x+20];
		}
		for( x = 0 ; x < 5 ; ++x ){
			D[x] = C[(x+4)%5] ^ SX_ROTL64(C[(x+1)%5],1);
		}
		for( x = 0 ; x < 5 ; ++x ){
			for( y = 0 ; y < 5 ; ++y ){
				A[x+5*y] ^= D[x];
			}
		}
		/* rho + pi: lane (x,y) moves to (y, 2x+3y) */
		for( x = 0 ; x < 5 ; ++x ){
			for( y = 0 ; y < 5 ; ++y ){
				int r = aKeccakRot[x+5*y];
				sxu64 v = A[x+5*y];
				B[y + 5*((2*x+3*y)%5)] = r ? SX_ROTL64(v,r) : v;
			}
		}
		for( y = 0 ; y < 5 ; ++y ){
			for( x = 0 ; x < 5 ; ++x ){
				A[x+5*y] = B[x+5*y] ^ ((~B[(x+1)%5+5*y]) & B[(x+2)%5+5*y]);
			}
		}
		A[0] ^= aKeccakRc[i];
	}
}
PH7_PRIVATE void KeccakInit(KeccakContext *pCtx,int nDigestLen)
{
	int i;
	for( i = 0 ; i < 25 ; ++i ){
		pCtx->A[i] = 0;
	}
	pCtx->nDigestLen = nDigestLen;
	pCtx->nRate = (sxu32)(200 - 2*nDigestLen);
	pCtx->nIndex = 0;
}
PH7_PRIVATE void KeccakUpdate(KeccakContext *pCtx,const unsigned char *data,unsigned int len)
{
	unsigned int i;
	while( len > 0 ){
		/* A whole block starting on a block boundary is absorbed LANE by lane:
		 * the byte-at-a-time path below is a read-modify-write per byte, which
		 * is what a large hash_file() would otherwise pay for every byte. */
		if( pCtx->nIndex == 0 && len >= pCtx->nRate ){
			for( i = 0 ; i < pCtx->nRate ; i += 8 ){
				pCtx->A[i >> 3] ^= SxGet64Le(&data[i]);
			}
			KeccakF1600(pCtx->A);
			data += pCtx->nRate;
			len -= pCtx->nRate;
			continue;
		}
		pCtx->A[pCtx->nIndex >> 3] ^= (sxu64)data[0] << ((pCtx->nIndex & 7) * 8);
		pCtx->nIndex++;
		data++;
		len--;
		if( pCtx->nIndex == pCtx->nRate ){
			KeccakF1600(pCtx->A);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void KeccakFinal(KeccakContext *pCtx,unsigned char *digest)
{
	int i;
	/* SHA-3's domain separation (0x06) and the rate's last bit; the two can
	 * land on the same byte when only one byte of the block is free. */
	pCtx->A[pCtx->nIndex >> 3] ^= (sxu64)0x06 << ((pCtx->nIndex & 7) * 8);
	pCtx->A[(pCtx->nRate-1) >> 3] ^= (sxu64)0x80 << (((pCtx->nRate-1) & 7) * 8);
	KeccakF1600(pCtx->A);
	for( i = 0 ; i < pCtx->nDigestLen ; ++i ){
		digest[i] = (unsigned char)((pCtx->A[i >> 3] >> ((i & 7) * 8)) & 0xff);
	}
}
/*
 * RIPEMD-128/160/256/320. Two parallel lines over the same 64-byte block: the
 * 128/160 pair COMBINES them into one chaining value, the 256/320 pair keeps
 * both and swaps one word between them after each round, which is why their
 * digests are twice as wide without being twice as strong.
 */
static const unsigned char aRmdRL[80] = {
	0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,
	7,4,13,1,10,6,15,3,12,0,9,5,2,14,11,8,
	3,10,14,4,9,15,8,1,2,7,0,6,13,11,5,12,
	1,9,11,10,0,8,12,4,13,3,7,15,14,5,6,2,
	4,0,5,9,7,12,2,10,14,1,3,8,11,6,15,13,
};
static const unsigned char aRmdRR[80] = {
	5,14,7,0,9,2,11,4,13,6,15,8,1,10,3,12,
	6,11,3,7,0,13,5,10,14,15,8,12,4,9,1,2,
	15,5,1,3,7,14,6,9,11,8,12,2,10,0,4,13,
	8,6,4,1,3,11,15,0,5,12,2,13,9,7,10,14,
	12,15,10,4,1,5,8,7,6,2,13,14,0,3,9,11,
};
static const unsigned char aRmdSL[80] = {
	11,14,15,12,5,8,7,9,11,13,14,15,6,7,9,8,
	7,6,8,13,11,9,7,15,7,12,15,9,11,7,13,12,
	11,13,6,7,14,9,13,15,14,8,13,6,5,12,7,5,
	11,12,14,15,14,15,9,8,9,14,5,6,8,6,5,12,
	9,15,5,11,6,8,13,12,5,12,13,14,11,8,5,6,
};
static const unsigned char aRmdSR[80] = {
	8,9,9,11,13,15,15,5,7,7,8,11,14,14,12,6,
	9,13,15,7,12,8,9,11,7,7,12,7,6,15,13,11,
	9,7,15,11,8,6,6,14,12,13,5,14,13,13,7,5,
	15,5,8,11,14,14,6,14,6,9,12,9,12,5,15,8,
	8,5,12,9,12,5,14,6,8,13,6,5,15,13,11,11,
};
static const sxu32 aRmdKL[5] = { 0x00000000u,0x5a827999u,0x6ed9eba1u,0x8f1bbcdcu,0xa953fd4eu };
/* the right line's constants, and its LAST round is the unkeyed one */
static const sxu32 aRmdKR160[5] = { 0x50a28be6u,0x5c4dd124u,0x6d703ef3u,0x7a6d76e9u,0x00000000u };
static const sxu32 aRmdKR128[5] = { 0x50a28be6u,0x5c4dd124u,0x6d703ef3u,0x00000000u,0x00000000u };
static sxu32 RmdF(int j,sxu32 x,sxu32 y,sxu32 z)
{
	switch( j ){
		case 0:  return x ^ y ^ z;
		case 1:  return (x & y) | (~x & z);
		case 2:  return (x | ~y) ^ z;
		case 3:  return (x & z) | (y & ~z);
		default: return x ^ (y | ~z);
	}
}
static void RipemdTransform(RipemdContext *pCtx,const unsigned char block[64])
{
	sxu32 X[16];
	sxu32 al,bl,cl,dl,el,ar,br,cr,dr,er,t;
	int j,nRound,bWide,i;
	for( i = 0 ; i < 16 ; ++i ){
		X[i] = SxGet32Le(&block[i*4]);
	}
	nRound = (pCtx->nKind == RMD_128 || pCtx->nKind == RMD_256) ? 64 : 80;
	bWide = (pCtx->nKind == RMD_256 || pCtx->nKind == RMD_320);
	al = pCtx->state[0]; bl = pCtx->state[1]; cl = pCtx->state[2];
	dl = pCtx->state[3]; el = pCtx->state[4];
	if( bWide ){
		ar = pCtx->state[5]; br = pCtx->state[6]; cr = pCtx->state[7];
		dr = pCtx->state[8]; er = pCtx->state[9];
	}else{
		ar = al; br = bl; cr = cl; dr = dl; er = el;
	}
	for( j = 0 ; j < nRound ; ++j ){
		int r = j / 16;
		int nLeftF = r;
		int nRightF = (nRound == 80 ? 4 - r : 3 - r);
		sxu32 kl = aRmdKL[r];
		sxu32 kr = (nRound == 80 ? aRmdKR160[r] : aRmdKR128[r]);
		/* left line */
		t = al + RmdF(nLeftF,bl,cl,dl) + X[aRmdRL[j]] + kl;
		t = SX_ROTL32(t,aRmdSL[j]);
		if( nRound == 80 ){
			t += el;
			al = el; el = dl; dl = SX_ROTL32(cl,10); cl = bl; bl = t;
		}else{
			al = dl; dl = cl; cl = bl; bl = t;
		}
		/* right line */
		t = ar + RmdF(nRightF,br,cr,dr) + X[aRmdRR[j]] + kr;
		t = SX_ROTL32(t,aRmdSR[j]);
		if( nRound == 80 ){
			t += er;
			ar = er; er = dr; dr = SX_ROTL32(cr,10); cr = br; br = t;
		}else{
			ar = dr; dr = cr; cr = br; br = t;
		}
		/* the wide variants exchange one word between the lines per round */
		if( bWide && (j % 16) == 15 ){
			if( nRound == 80 ){
				switch( r ){
					case 0: t = bl; bl = br; br = t; break;
					case 1: t = dl; dl = dr; dr = t; break;
					case 2: t = al; al = ar; ar = t; break;
					case 3: t = cl; cl = cr; cr = t; break;
					default: t = el; el = er; er = t; break;
				}
			}else{
				switch( r ){
					case 0: t = al; al = ar; ar = t; break;
					case 1: t = bl; bl = br; br = t; break;
					case 2: t = cl; cl = cr; cr = t; break;
					default: t = dl; dl = dr; dr = t; break;
				}
			}
		}
	}
	if( bWide ){
		pCtx->state[0] += al; pCtx->state[1] += bl; pCtx->state[2] += cl;
		pCtx->state[3] += dl; pCtx->state[4] += el;
		pCtx->state[5] += ar; pCtx->state[6] += br; pCtx->state[7] += cr;
		pCtx->state[8] += dr; pCtx->state[9] += er;
	}else if( nRound == 80 ){
		t = pCtx->state[1] + cl + dr;
		pCtx->state[1] = pCtx->state[2] + dl + er;
		pCtx->state[2] = pCtx->state[3] + el + ar;
		pCtx->state[3] = pCtx->state[4] + al + br;
		pCtx->state[4] = pCtx->state[0] + bl + cr;
		pCtx->state[0] = t;
	}else{
		t = pCtx->state[1] + cl + dr;
		pCtx->state[1] = pCtx->state[2] + dl + ar;
		pCtx->state[2] = pCtx->state[3] + al + br;
		pCtx->state[3] = pCtx->state[0] + bl + cr;
		pCtx->state[0] = t;
	}
}
PH7_PRIVATE void RipemdInit(RipemdContext *pCtx,int nKind)
{
	pCtx->nKind = nKind;
	pCtx->nLen = 0;
	pCtx->nIndex = 0;
	SyZero(pCtx->buffer,sizeof(pCtx->buffer));
	pCtx->state[0] = 0x67452301u;
	pCtx->state[1] = 0xefcdab89u;
	pCtx->state[2] = 0x98badcfeu;
	pCtx->state[3] = 0x10325476u;
	pCtx->state[4] = 0xc3d2e1f0u;
	/* the wide variants' second line starts from the nibble-reversed constants */
	pCtx->state[5] = 0x76543210u;
	pCtx->state[6] = 0xfedcba98u;
	pCtx->state[7] = 0x89abcdefu;
	pCtx->state[8] = 0x01234567u;
	pCtx->state[9] = 0x3c2d1e0fu;
}
PH7_PRIVATE void RipemdUpdate(RipemdContext *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	if( pCtx->nIndex > 0 ){
		sxu32 n = 64 - pCtx->nIndex;
		if( len < n ){
			SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],len);
			pCtx->nIndex += len;
			return;
		}
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		RipemdTransform(pCtx,pCtx->buffer);
		pCtx->nIndex = 0;
		data += n;
		len -= n;
	}
	while( len >= 64 ){
		RipemdTransform(pCtx,data);
		data += 64;
		len -= 64;
	}
	if( len > 0 ){
		SyMemcpy(data,pCtx->buffer,len);
		pCtx->nIndex = len;
	}
}
PH7_PRIVATE void RipemdFinal(RipemdContext *pCtx,unsigned char *digest)
{
	unsigned char zPad[72];
	sxu64 nBits = pCtx->nLen * 8;
	sxu32 nPad;
	int i,nWord;
	SyZero(zPad,sizeof(zPad));
	zPad[0] = 0x80;
	nPad = (pCtx->nIndex < 56) ? (56 - pCtx->nIndex) : (120 - pCtx->nIndex);
	for( i = 0 ; i < 8 ; ++i ){
		zPad[nPad+i] = (unsigned char)((nBits >> (i*8)) & 0xff);
	}
	RipemdUpdate(pCtx,zPad,nPad+8);
	switch( pCtx->nKind ){
		case RMD_128: nWord = 4; break;
		case RMD_160: nWord = 5; break;
		case RMD_256: nWord = 8; break;
		default:      nWord = 10; break;
	}
	/* RIPEMD-256 keeps the four words of each line, not the first eight */
	for( i = 0 ; i < nWord ; ++i ){
		int k = i;
		if( pCtx->nKind == RMD_256 && i >= 4 ){
			k = i + 1;   /* skip the unused fifth word of the left line */
		}
		digest[i*4]   = (unsigned char)(pCtx->state[k] & 0xff);
		digest[i*4+1] = (unsigned char)((pCtx->state[k] >> 8) & 0xff);
		digest[i*4+2] = (unsigned char)((pCtx->state[k] >> 16) & 0xff);
		digest[i*4+3] = (unsigned char)((pCtx->state[k] >> 24) & 0xff);
	}
}
#endif /* PH7_DISABLE_HASH_FUNC */
PH7_PRIVATE sxi32 SyBinToHexConsumer(const void *pIn,sxu32 nLen,ProcConsumer xConsumer,void *pConsumerData)
{
	static const unsigned char zHexTab[] = "0123456789abcdef";
	const unsigned char *zIn,*zEnd;
	unsigned char zOut[3];
	sxi32 rc;
#if defined(UNTRUST)
	if( pIn == 0 || xConsumer == 0 ){
		return SXERR_EMPTY;
	}
#endif
	zIn   = (const unsigned char *)pIn;
	zEnd  = &zIn[nLen];
	for(;;){
		if( zIn >= zEnd  ){
			break;
		}
		zOut[0] = zHexTab[zIn[0] >> 4];  zOut[1] = zHexTab[zIn[0] & 0x0F];
		rc = xConsumer((const void *)zOut,sizeof(char)*2,pConsumerData);
		if( rc != SXRET_OK ){
			return rc;
		}
		zIn++;
	}
        return SXRET_OK;
}
#ifndef PH7_DISABLE_HASH_FUNC
/*
 * ---------------------------------------------------------------------------
 * XXH3 (64- and 128-bit)
 * ---------------------------------------------------------------------------
 * The third xxHash design, and a different algorithm from xxh64 rather than a
 * wider one: short inputs are mixed directly against a 192-byte SECRET, and
 * only past 240 bytes does an eight-lane accumulator loop run. php's ext/hash
 * exposes both widths, and the 128-bit digest is the pair {high, low} written
 * big-endian, whose low half IS the 64-bit answer for the same input.
 *
 * The secret is one of three things, and php lets a caller pick: the
 * algorithm's own constant (below), one DERIVED from a 64-bit seed, or one the
 * caller supplied whole (at least XXH3_SECRET_MIN bytes). A seed also enters
 * the short paths directly, so a seeded digest of a 3-byte input differs from
 * an unseeded one even though the derived secret is only read past 240 bytes.
 */
static const unsigned char zXxh3Secret[XXH3_SECRET_SIZE] = {
	0xb8,0xfe,0x6c,0x39,0x23,0xa4,0x4b,0xbe,0x7c,0x01,0x81,0x2c,0xf7,0x21,0xad,0x1c,
	0xde,0xd4,0x6d,0xe9,0x83,0x90,0x97,0xdb,0x72,0x40,0xa4,0xa4,0xb7,0xb3,0x67,0x1f,
	0xcb,0x79,0xe6,0x4e,0xcc,0xc0,0xe5,0x78,0x82,0x5a,0xd0,0x7d,0xcc,0xff,0x72,0x21,
	0xb8,0x08,0x46,0x74,0xf7,0x43,0x24,0x8e,0xe0,0x35,0x90,0xe6,0x81,0x3a,0x26,0x4c,
	0x3c,0x28,0x52,0xbb,0x91,0xc3,0x00,0xcb,0x88,0xd0,0x65,0x8b,0x1b,0x53,0x2e,0xa3,
	0x71,0x64,0x48,0x97,0xa2,0x0d,0xf9,0x4e,0x38,0x19,0xef,0x46,0xa9,0xde,0xac,0xd8,
	0xa8,0xfa,0x76,0x3f,0xe3,0x9c,0x34,0x3f,0xf9,0xdc,0xbb,0xc7,0xc7,0x0b,0x4f,0x1d,
	0x8a,0x51,0xe0,0x4b,0xcd,0xb4,0x59,0x31,0xc8,0x9f,0x7e,0xc9,0xd9,0x78,0x73,0x64,
	0xea,0xc5,0xac,0x83,0x34,0xd3,0xeb,0xc3,0xc5,0x81,0xa0,0xff,0xfa,0x13,0x63,0xeb,
	0x17,0x0d,0xdd,0x51,0xb7,0xf0,0xda,0x49,0xd3,0x16,0x55,0x26,0x29,0xd4,0x68,0x9e,
	0x2b,0x16,0xbe,0x58,0x7d,0x47,0xa1,0xfc,0x8f,0xf8,0xb8,0xd1,0x7a,0xd0,0x31,0xce,
	0x45,0xcb,0x3a,0x8f,0x95,0x16,0x04,0x28,0xaf,0xd7,0xfb,0xca,0xbb,0x4b,0x40,0x7e
};
#define XXH3_SECRET_CONSUME_RATE  8   /* secret bytes advanced per stripe */
#define XXH3_SECRET_MERGEACCS     11  /* where the final merge reads the secret */
#define XXH3_SECRET_LASTACC       7   /* ...and where the LAST stripe reads it */
#define XXH3_MIDSIZE_STARTOFFSET  3
#define XXH3_MIDSIZE_LASTOFFSET   17
#define XXH3_BUFFER_STRIPES       (XXH3_BUFFER_SIZE / XXH3_STRIPE_LEN)

static sxu32 Xxh3Swap32(sxu32 x)
{
	return ((x << 24) & 0xff000000u) | ((x << 8) & 0x00ff0000u)
	     | ((x >> 8) & 0x0000ff00u) | ((x >> 24) & 0x000000ffu);
}
static sxu64 Xxh3Swap64(sxu64 x)
{
	return ((x << 56) & 0xff00000000000000ULL) | ((x << 40) & 0x00ff000000000000ULL)
	     | ((x << 24) & 0x0000ff0000000000ULL) | ((x << 8)  & 0x000000ff00000000ULL)
	     | ((x >> 8)  & 0x00000000ff000000ULL) | ((x >> 24) & 0x0000000000ff0000ULL)
	     | ((x >> 40) & 0x000000000000ff00ULL) | ((x >> 56) & 0x00000000000000ffULL);
}
/* The 64x64 -> 128 product, folded to 64 by xor. Written in 32-bit halves so it
 * needs no 128-bit integer type -- MSVC has none. */
static void Xxh3Mul128(sxu64 a,sxu64 b,sxu64 *pLow,sxu64 *pHigh)
{
	sxu64 lo_lo = (sxu64)(sxu32)a * (sxu64)(sxu32)b;
	sxu64 hi_lo = (a >> 32) * (sxu64)(sxu32)b;
	sxu64 lo_hi = (sxu64)(sxu32)a * (b >> 32);
	sxu64 hi_hi = (a >> 32) * (b >> 32);
	sxu64 cross = (lo_lo >> 32) + (sxu64)(sxu32)hi_lo + lo_hi;
	*pHigh = (cross >> 32) + (hi_lo >> 32) + hi_hi;
	*pLow = (cross << 32) | (sxu64)(sxu32)lo_lo;
}
static sxu64 Xxh3Fold(sxu64 a,sxu64 b)
{
	sxu64 lo,hi;
	Xxh3Mul128(a,b,&lo,&hi);
	return lo ^ hi;
}
static sxu64 Xxh3Avalanche(sxu64 h)
{
	h ^= h >> 37;
	h *= 0x165667919E3779F9ULL;
	h ^= h >> 32;
	return h;
}
static sxu64 Xxh64Avalanche(sxu64 h)
{
	h ^= h >> 33;
	h *= XXH64_P2;
	h ^= h >> 29;
	h *= XXH64_P3;
	h ^= h >> 32;
	return h;
}
static sxu64 Xxh3Rrmxmx(sxu64 h,sxu64 nLen)
{
	h ^= SX_ROTL64(h,49) ^ SX_ROTL64(h,24);
	h *= 0x9FB21C651E98DF25ULL;
	h ^= (h >> 35) + nLen;
	h *= 0x9FB21C651E98DF25ULL;
	return h ^ (h >> 28);
}
static sxu64 Xxh3Mix16(const unsigned char *zIn,const unsigned char *zSecret,sxu64 nSeed)
{
	return Xxh3Fold(SxGet64Le(zIn)     ^ (SxGet64Le(zSecret)     + nSeed),
	                SxGet64Le(&zIn[8]) ^ (SxGet64Le(&zSecret[8]) - nSeed));
}
/* ---- the short paths, 64-bit ---- */
static sxu64 Xxh3Len1to3(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	sxu32 c1 = z[0],c2 = z[n >> 1],c3 = z[n - 1];
	sxu32 nComb = (c1 << 16) | (c2 << 24) | c3 | (n << 8);
	sxu64 nFlip = (sxu64)(SxGet32Le(zS) ^ SxGet32Le(&zS[4])) + nSeed;
	return Xxh64Avalanche((sxu64)nComb ^ nFlip);
}
static sxu64 Xxh3Len4to8(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	sxu64 nIn,nFlip;
	nSeed ^= (sxu64)Xxh3Swap32((sxu32)nSeed) << 32;
	nIn = (sxu64)SxGet32Le(&z[n - 4]) + ((sxu64)SxGet32Le(z) << 32);
	nFlip = (SxGet64Le(&zS[8]) ^ SxGet64Le(&zS[16])) - nSeed;
	return Xxh3Rrmxmx(nIn ^ nFlip,(sxu64)n);
}
static sxu64 Xxh3Len9to16(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	sxu64 nFlip1 = (SxGet64Le(&zS[24]) ^ SxGet64Le(&zS[32])) + nSeed;
	sxu64 nFlip2 = (SxGet64Le(&zS[40]) ^ SxGet64Le(&zS[48])) - nSeed;
	sxu64 nLo = SxGet64Le(z) ^ nFlip1;
	sxu64 nHi = SxGet64Le(&z[n - 8]) ^ nFlip2;
	sxu64 nAcc = (sxu64)n + Xxh3Swap64(nLo) + nHi + Xxh3Fold(nLo,nHi);
	return Xxh3Avalanche(nAcc);
}
static sxu64 Xxh3Len0to16(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	if( n > 8 ){
		return Xxh3Len9to16(z,n,zS,nSeed);
	}
	if( n >= 4 ){
		return Xxh3Len4to8(z,n,zS,nSeed);
	}
	if( n > 0 ){
		return Xxh3Len1to3(z,n,zS,nSeed);
	}
	return Xxh64Avalanche(nSeed ^ (SxGet64Le(&zS[56]) ^ SxGet64Le(&zS[64])));
}
static sxu64 Xxh3Len17to128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	sxu64 nAcc = (sxu64)n * XXH64_P1;
	if( n > 32 ){
		if( n > 64 ){
			if( n > 96 ){
				nAcc += Xxh3Mix16(&z[48],&zS[96],nSeed);
				nAcc += Xxh3Mix16(&z[n - 64],&zS[112],nSeed);
			}
			nAcc += Xxh3Mix16(&z[32],&zS[64],nSeed);
			nAcc += Xxh3Mix16(&z[n - 48],&zS[80],nSeed);
		}
		nAcc += Xxh3Mix16(&z[16],&zS[32],nSeed);
		nAcc += Xxh3Mix16(&z[n - 32],&zS[48],nSeed);
	}
	nAcc += Xxh3Mix16(z,zS,nSeed);
	nAcc += Xxh3Mix16(&z[n - 16],&zS[16],nSeed);
	return Xxh3Avalanche(nAcc);
}
static sxu64 Xxh3Len129to240(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed)
{
	sxu64 nAcc = (sxu64)n * XXH64_P1;
	sxu32 i,nRounds = n / 16;
	for( i = 0 ; i < 8 ; ++i ){
		nAcc += Xxh3Mix16(&z[16*i],&zS[16*i],nSeed);
	}
	nAcc = Xxh3Avalanche(nAcc);
	for( i = 8 ; i < nRounds ; ++i ){
		nAcc += Xxh3Mix16(&z[16*i],&zS[16*(i - 8) + XXH3_MIDSIZE_STARTOFFSET],nSeed);
	}
	nAcc += Xxh3Mix16(&z[n - 16],&zS[XXH3_SECRET_MIN - XXH3_MIDSIZE_LASTOFFSET],nSeed);
	return Xxh3Avalanche(nAcc);
}
/* ---- the short paths, 128-bit ---- */
static void Xxh3Len1to3_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	sxu32 c1 = z[0],c2 = z[n >> 1],c3 = z[n - 1];
	sxu32 nCombL = (c1 << 16) | (c2 << 24) | c3 | (n << 8);
	sxu32 nCombH = SX_ROTL32(Xxh3Swap32(nCombL),13);
	sxu64 nFlipL = (sxu64)(SxGet32Le(zS) ^ SxGet32Le(&zS[4])) + nSeed;
	sxu64 nFlipH = (sxu64)(SxGet32Le(&zS[8]) ^ SxGet32Le(&zS[12])) - nSeed;
	*pLow  = Xxh64Avalanche((sxu64)nCombL ^ nFlipL);
	*pHigh = Xxh64Avalanche((sxu64)nCombH ^ nFlipH);
}
static void Xxh3Len4to8_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	sxu64 nIn,nFlip,nLo,nHi;
	nSeed ^= (sxu64)Xxh3Swap32((sxu32)nSeed) << 32;
	nIn = (sxu64)SxGet32Le(z) + ((sxu64)SxGet32Le(&z[n - 4]) << 32);
	nFlip = (SxGet64Le(&zS[16]) ^ SxGet64Le(&zS[24])) + nSeed;
	Xxh3Mul128(nIn ^ nFlip,XXH64_P1 + ((sxu64)n << 2),&nLo,&nHi);
	nHi += (nLo << 1);
	nLo ^= (nHi >> 3);
	nLo ^= nLo >> 35;
	nLo *= 0x9FB21C651E98DF25ULL;
	nLo ^= nLo >> 28;
	*pLow = nLo;
	*pHigh = Xxh3Avalanche(nHi);
}
static void Xxh3Len9to16_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	sxu64 nFlipL = (SxGet64Le(&zS[32]) ^ SxGet64Le(&zS[40])) - nSeed;
	sxu64 nFlipH = (SxGet64Le(&zS[48]) ^ SxGet64Le(&zS[56])) + nSeed;
	sxu64 nInLo = SxGet64Le(z);
	sxu64 nInHi = SxGet64Le(&z[n - 8]);
	sxu64 mLo,mHi,hLo,hHi;
	Xxh3Mul128(nInLo ^ nInHi ^ nFlipL,XXH64_P1,&mLo,&mHi);
	mLo += (sxu64)(n - 1) << 54;
	nInHi ^= nFlipH;
	/* The reference's 64-bit arm: the 32-bit halves are folded in by hand so a
	 * platform without a 128-bit type answers the same. */
	mHi += nInHi + (sxu64)(sxu32)nInHi * (sxu64)(XXH32_P2 - 1);
	mLo ^= Xxh3Swap64(mHi);
	Xxh3Mul128(mLo,XXH64_P2,&hLo,&hHi);
	hHi += mHi * XXH64_P2;
	*pLow = Xxh3Avalanche(hLo);
	*pHigh = Xxh3Avalanche(hHi);
}
static void Xxh3Len0to16_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	if( n > 8 ){
		Xxh3Len9to16_128(z,n,zS,nSeed,pLow,pHigh);
		return;
	}
	if( n >= 4 ){
		Xxh3Len4to8_128(z,n,zS,nSeed,pLow,pHigh);
		return;
	}
	if( n > 0 ){
		Xxh3Len1to3_128(z,n,zS,nSeed,pLow,pHigh);
		return;
	}
	*pLow  = Xxh64Avalanche(nSeed ^ (SxGet64Le(&zS[64]) ^ SxGet64Le(&zS[72])));
	*pHigh = Xxh64Avalanche(nSeed ^ (SxGet64Le(&zS[80]) ^ SxGet64Le(&zS[88])));
}
/* The 128-bit mixer: two 16-byte halves, each folded into one accumulator and
 * xored with the OTHER half's words. */
static void Xxh3Mix32(sxu64 *pLow,sxu64 *pHigh,const unsigned char *z1,const unsigned char *z2,
	const unsigned char *zS,sxu64 nSeed)
{
	*pLow += Xxh3Mix16(z1,zS,nSeed);
	*pLow ^= SxGet64Le(z2) + SxGet64Le(&z2[8]);
	*pHigh += Xxh3Mix16(z2,&zS[16],nSeed);
	*pHigh ^= SxGet64Le(z1) + SxGet64Le(&z1[8]);
}
static void Xxh3Len17to128_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	sxu64 aLo = (sxu64)n * XXH64_P1,aHi = 0;
	if( n > 32 ){
		if( n > 64 ){
			if( n > 96 ){
				Xxh3Mix32(&aLo,&aHi,&z[48],&z[n - 64],&zS[96],nSeed);
			}
			Xxh3Mix32(&aLo,&aHi,&z[32],&z[n - 48],&zS[64],nSeed);
		}
		Xxh3Mix32(&aLo,&aHi,&z[16],&z[n - 32],&zS[32],nSeed);
	}
	Xxh3Mix32(&aLo,&aHi,z,&z[n - 16],zS,nSeed);
	*pLow = Xxh3Avalanche(aLo + aHi);
	*pHigh = (sxu64)0 - Xxh3Avalanche((aLo * XXH64_P1) + (aHi * XXH64_P4)
		+ (((sxu64)n - nSeed) * XXH64_P2));
}
static void Xxh3Len129to240_128(const unsigned char *z,sxu32 n,const unsigned char *zS,sxu64 nSeed,
	sxu64 *pLow,sxu64 *pHigh)
{
	sxu64 aLo = (sxu64)n * XXH64_P1,aHi = 0;
	sxu32 i,nRounds = n / 32;
	for( i = 0 ; i < 4 ; ++i ){
		Xxh3Mix32(&aLo,&aHi,&z[32*i],&z[32*i + 16],&zS[32*i],nSeed);
	}
	aLo = Xxh3Avalanche(aLo);
	aHi = Xxh3Avalanche(aHi);
	for( i = 4 ; i < nRounds ; ++i ){
		Xxh3Mix32(&aLo,&aHi,&z[32*i],&z[32*i + 16],
			&zS[XXH3_MIDSIZE_STARTOFFSET + 32*(i - 4)],nSeed);
	}
	Xxh3Mix32(&aLo,&aHi,&z[n - 16],&z[n - 32],
		&zS[XXH3_SECRET_MIN - XXH3_MIDSIZE_LASTOFFSET - 16],(sxu64)0 - nSeed);
	*pLow = Xxh3Avalanche(aLo + aHi);
	*pHigh = (sxu64)0 - Xxh3Avalanche((aLo * XXH64_P1) + (aHi * XXH64_P4)
		+ (((sxu64)n - nSeed) * XXH64_P2));
}
/* ---- the long path: the eight-lane accumulator ---- */
static void Xxh3Accumulate512(sxu64 *acc,const unsigned char *z,const unsigned char *zS)
{
	int i;
	for( i = 0 ; i < XXH3_ACC_NB ; ++i ){
		sxu64 nData = SxGet64Le(&z[8*i]);
		sxu64 nKey = nData ^ SxGet64Le(&zS[8*i]);
		acc[i ^ 1] += nData;   /* the adjacent lane, which is what makes it a mix */
		acc[i] += (sxu64)(sxu32)nKey * (sxu64)(sxu32)(nKey >> 32);
	}
}
static void Xxh3Accumulate(sxu64 *acc,const unsigned char *z,const unsigned char *zS,sxu32 nStripes)
{
	sxu32 n;
	for( n = 0 ; n < nStripes ; ++n ){
		Xxh3Accumulate512(acc,&z[n * XXH3_STRIPE_LEN],&zS[n * XXH3_SECRET_CONSUME_RATE]);
	}
}
static void Xxh3Scramble(sxu64 *acc,const unsigned char *zS)
{
	int i;
	for( i = 0 ; i < XXH3_ACC_NB ; ++i ){
		sxu64 v = acc[i];
		v ^= v >> 47;
		v ^= SxGet64Le(&zS[8*i]);
		v *= XXH32_P1;
		acc[i] = v;
	}
}
static sxu64 Xxh3MergeAccs(const sxu64 *acc,const unsigned char *zS,sxu64 nStart)
{
	sxu64 nRes = nStart;
	int i;
	for( i = 0 ; i < 4 ; ++i ){
		nRes += Xxh3Fold(acc[2*i] ^ SxGet64Le(&zS[16*i]),acc[2*i + 1] ^ SxGet64Le(&zS[16*i + 8]));
	}
	return Xxh3Avalanche(nRes);
}
static void Xxh3AccInit(sxu64 *acc)
{
	acc[0] = XXH32_P3; acc[1] = XXH64_P1; acc[2] = XXH64_P2; acc[3] = XXH64_P3;
	acc[4] = XXH64_P4; acc[5] = XXH32_P2; acc[6] = XXH64_P5; acc[7] = XXH32_P1;
}
static void Xxh3HashLongLoop(sxu64 *acc,const unsigned char *z,sxu64 nLen,
	const unsigned char *zS,sxu32 nSecret)
{
	sxu32 nStripesPerBlock = (nSecret - XXH3_STRIPE_LEN) / XXH3_SECRET_CONSUME_RATE;
	sxu64 nBlockLen = (sxu64)XXH3_STRIPE_LEN * nStripesPerBlock;
	sxu64 nBlocks = (nLen - 1) / nBlockLen;
	sxu64 n;
	sxu32 nStripes;
	for( n = 0 ; n < nBlocks ; ++n ){
		Xxh3Accumulate(acc,&z[n * nBlockLen],zS,nStripesPerBlock);
		Xxh3Scramble(acc,&zS[nSecret - XXH3_STRIPE_LEN]);
	}
	nStripes = (sxu32)(((nLen - 1) - (nBlockLen * nBlocks)) / XXH3_STRIPE_LEN);
	Xxh3Accumulate(acc,&z[nBlocks * nBlockLen],zS,nStripes);
	/* The last stripe is always the final 64 bytes, however they overlap. */
	Xxh3Accumulate512(acc,&z[nLen - XXH3_STRIPE_LEN],
		&zS[nSecret - XXH3_STRIPE_LEN - XXH3_SECRET_LASTACC]);
}
/* A seed with no caller secret means a DERIVED one: every 16-byte pair of the
 * default secret moved by the seed, up then down. */
static void Xxh3DeriveSecret(unsigned char *zOut,sxu64 nSeed)
{
	int i;
	for( i = 0 ; i < XXH3_SECRET_SIZE / 16 ; ++i ){
		sxu64 lo = SxGet64Le(&zXxh3Secret[16*i]) + nSeed;
		sxu64 hi = SxGet64Le(&zXxh3Secret[16*i + 8]) - nSeed;
		int k;
		for( k = 0 ; k < 8 ; ++k ){
			zOut[16*i + k] = (unsigned char)(lo >> (8*k));
			zOut[16*i + 8 + k] = (unsigned char)(hi >> (8*k));
		}
	}
}
/*
 * The one-shot digest of a whole buffer, which is also what a STREAMED digest
 * of 240 bytes or fewer runs at the end -- the accumulator loop never starts
 * below that, so the staged bytes are simply hashed here.
 */
static void Xxh3OneShot(const unsigned char *z,sxu32 n,int b128,sxu64 nSeed,
	const unsigned char *zS,sxu32 nSecret,sxu64 *pLow,sxu64 *pHigh)
{
	if( n <= 16 ){
		if( b128 ){
			Xxh3Len0to16_128(z,n,zS,nSeed,pLow,pHigh);
		}else{
			*pLow = Xxh3Len0to16(z,n,zS,nSeed);
		}
		return;
	}
	if( n <= 128 ){
		if( b128 ){
			Xxh3Len17to128_128(z,n,zS,nSeed,pLow,pHigh);
		}else{
			*pLow = Xxh3Len17to128(z,n,zS,nSeed);
		}
		return;
	}
	if( n <= XXH3_MIDSIZE_MAX ){
		if( b128 ){
			Xxh3Len129to240_128(z,n,zS,nSeed,pLow,pHigh);
		}else{
			*pLow = Xxh3Len129to240(z,n,zS,nSeed);
		}
		return;
	}
	{
		sxu64 acc[XXH3_ACC_NB];
		Xxh3AccInit(acc);
		Xxh3HashLongLoop(acc,z,(sxu64)n,zS,nSecret);
		*pLow = Xxh3MergeAccs(acc,&zS[XXH3_SECRET_MERGEACCS],(sxu64)n * XXH64_P1);
		if( b128 ){
			*pHigh = Xxh3MergeAccs(acc,&zS[nSecret - XXH3_ACC_NB*8 - XXH3_SECRET_MERGEACCS],
				~((sxu64)n * XXH64_P2));
		}
	}
}
/*
 * Start a context. A caller SECRET is used as given (php has already screened
 * its length); a seed with no secret derives one; neither means the algorithm's
 * own constant. The seed is remembered either way, because the short paths read
 * it directly and a digest below 241 bytes re-runs them.
 */
PH7_PRIVATE void Xxh3Init(Xxh3Context *pCtx,int b128,sxu64 nSeed,
	const unsigned char *zSecret,sxu32 nSecret)
{
	SyZero(pCtx,sizeof(*pCtx));
	pCtx->b128 = b128;
	pCtx->nSeed = nSeed;
	Xxh3AccInit(pCtx->acc);
	if( zSecret != 0 && nSecret >= XXH3_SECRET_MIN ){
		if( nSecret > XXH3_SECRET_MAX ){
			nSecret = XXH3_SECRET_MAX;   /* php's own cap (the caller warned) */
		}
		SyMemcpy(zSecret,pCtx->zSecret,nSecret);
		pCtx->nSecret = nSecret;
	}else if( nSeed != 0 ){
		Xxh3DeriveSecret(pCtx->zSecret,nSeed);
		pCtx->nSecret = XXH3_SECRET_SIZE;
		pCtx->bUseSeed = 1;
	}else{
		SyMemcpy(zXxh3Secret,pCtx->zSecret,XXH3_SECRET_SIZE);
		pCtx->nSecret = XXH3_SECRET_SIZE;
	}
	pCtx->nSecretLimit = pCtx->nSecret - XXH3_STRIPE_LEN;
	pCtx->nStripesPerBlock = pCtx->nSecretLimit / XXH3_SECRET_CONSUME_RATE;
}
/* One buffer's worth of stripes, wrapping at the end of the secret's block. */
static void Xxh3ConsumeStripes(Xxh3Context *pCtx,const unsigned char *z,sxu32 nStripes)
{
	if( pCtx->nStripesPerBlock - pCtx->nStripesSoFar <= nStripes ){
		sxu32 nToEnd = pCtx->nStripesPerBlock - pCtx->nStripesSoFar;
		sxu32 nAfter = nStripes - nToEnd;
		Xxh3Accumulate(pCtx->acc,z,
			&pCtx->zSecret[pCtx->nStripesSoFar * XXH3_SECRET_CONSUME_RATE],nToEnd);
		Xxh3Scramble(pCtx->acc,&pCtx->zSecret[pCtx->nSecretLimit]);
		Xxh3Accumulate(pCtx->acc,&z[nToEnd * XXH3_STRIPE_LEN],pCtx->zSecret,nAfter);
		pCtx->nStripesSoFar = nAfter;
	}else{
		Xxh3Accumulate(pCtx->acc,z,
			&pCtx->zSecret[pCtx->nStripesSoFar * XXH3_SECRET_CONSUME_RATE],nStripes);
		pCtx->nStripesSoFar += nStripes;
	}
}
PH7_PRIVATE void Xxh3Update(Xxh3Context *pCtx,const unsigned char *data,unsigned int len)
{
	const unsigned char *zEnd = &data[len];
	if( len < 1 ){
		return;
	}
	pCtx->nTotal += len;
	if( pCtx->nBuffered + len <= XXH3_BUFFER_SIZE ){
		SyMemcpy(data,&pCtx->zBuf[pCtx->nBuffered],len);
		pCtx->nBuffered += len;
		return;
	}
	if( pCtx->nBuffered > 0 ){
		sxu32 nLoad = XXH3_BUFFER_SIZE - pCtx->nBuffered;
		SyMemcpy(data,&pCtx->zBuf[pCtx->nBuffered],nLoad);
		data += nLoad;
		Xxh3ConsumeStripes(pCtx,pCtx->zBuf,XXH3_BUFFER_STRIPES);
		pCtx->nBuffered = 0;
	}
	/* Strictly less at BOTH ends: a feed that ends exactly on a buffer boundary
	 * leaves that whole buffer STAGED rather than consuming it, because the
	 * final stripe is always accumulated separately (with its own secret
	 * offset) by the digest. Consuming it here counts it twice, which shows up
	 * only when the total is a multiple of the buffer -- 512, 1024, 2048. */
	if( &data[XXH3_BUFFER_SIZE] < zEnd ){
		const unsigned char *zLimit = zEnd - XXH3_BUFFER_SIZE;
		do {
			Xxh3ConsumeStripes(pCtx,data,XXH3_BUFFER_STRIPES);
			data += XXH3_BUFFER_SIZE;
		} while( data < zLimit );
		/* The tail of the last consumed buffer is kept at the END of the staging
		 * buffer: a digest with fewer than 64 bytes staged reads back into it for
		 * the last stripe, which always spans the final 64 bytes of the input. */
		SyMemcpy(&data[-XXH3_STRIPE_LEN],&pCtx->zBuf[XXH3_BUFFER_SIZE - XXH3_STRIPE_LEN],
			XXH3_STRIPE_LEN);
	}
	if( data < zEnd ){
		SyMemcpy(data,pCtx->zBuf,(sxu32)(zEnd - data));
		pCtx->nBuffered = (sxu32)(zEnd - data);
	}
}
PH7_PRIVATE void Xxh3Final(Xxh3Context *pCtx,unsigned char *digest)
{
	sxu64 nLow = 0,nHigh = 0;
	if( pCtx->nTotal > XXH3_MIDSIZE_MAX ){
		sxu64 acc[XXH3_ACC_NB];
		SyMemcpy(pCtx->acc,acc,sizeof(acc));
		if( pCtx->nBuffered >= XXH3_STRIPE_LEN ){
			sxu32 nStripes = (pCtx->nBuffered - 1) / XXH3_STRIPE_LEN;
			sxu32 nSoFar = pCtx->nStripesSoFar;
			Xxh3Context sTmp;
			/* The consume walks a COPY's cursor: a digest must not move the
			 * state, since php lets a context keep going afterwards. */
			SyMemcpy(pCtx,&sTmp,sizeof(sTmp));
			SyMemcpy(acc,sTmp.acc,sizeof(acc));
			sTmp.nStripesSoFar = nSoFar;
			Xxh3ConsumeStripes(&sTmp,sTmp.zBuf,nStripes);
			SyMemcpy(sTmp.acc,acc,sizeof(acc));
			Xxh3Accumulate512(acc,&pCtx->zBuf[pCtx->nBuffered - XXH3_STRIPE_LEN],
				&pCtx->zSecret[pCtx->nSecretLimit - XXH3_SECRET_LASTACC]);
		}else{
			unsigned char zLast[XXH3_STRIPE_LEN];
			sxu32 nCatchup = XXH3_STRIPE_LEN - pCtx->nBuffered;
			SyMemcpy(&pCtx->zBuf[XXH3_BUFFER_SIZE - nCatchup],zLast,nCatchup);
			SyMemcpy(pCtx->zBuf,&zLast[nCatchup],pCtx->nBuffered);
			Xxh3Accumulate512(acc,zLast,
				&pCtx->zSecret[pCtx->nSecretLimit - XXH3_SECRET_LASTACC]);
		}
		nLow = Xxh3MergeAccs(acc,&pCtx->zSecret[XXH3_SECRET_MERGEACCS],
			pCtx->nTotal * XXH64_P1);
		if( pCtx->b128 ){
			nHigh = Xxh3MergeAccs(acc,
				&pCtx->zSecret[pCtx->nSecret - XXH3_ACC_NB*8 - XXH3_SECRET_MERGEACCS],
				~(pCtx->nTotal * XXH64_P2));
		}
	}else{
		/* Everything fits in the staging buffer: the short paths decide, with the
		 * SEED where one was given (a derived secret alone is not the same thing). */
		Xxh3OneShot(pCtx->zBuf,(sxu32)pCtx->nTotal,pCtx->b128,
			pCtx->bUseSeed ? pCtx->nSeed : 0,
			pCtx->bUseSeed ? zXxh3Secret : pCtx->zSecret,pCtx->nSecret,&nLow,&nHigh);
	}
	if( pCtx->b128 ){
		SxPut64Be(digest,nHigh);
		SxPut64Be(&digest[8],nLow);
	}else{
		SxPut64Be(digest,nLow);
	}
}
/* Whirlpool's two constant tables, generated from the specification's three
 * 4-bit mini-boxes (E, its inverse, R) and its circulant row C = (1,1,4,1,8,5,2,9)
 * over GF(2^8) mod x^8+x^4+x^3+x^2+1: aWhirlT0[u] is S[u] times C, big-endian;
 * the other seven columns are its byte rotations. aWhirlRC[r] is round r+1's
 * constant row, S[8r..8r+7]. */
static const sxu64 aWhirlT0[256] = {
	0x18186018c07830d8ULL, 0x23238c2305af4626ULL, 0xc6c63fc67ef991b8ULL, 0xe8e887e8136fcdfbULL,
	0x878726874ca113cbULL, 0xb8b8dab8a9626d11ULL, 0x0101040108050209ULL, 0x4f4f214f426e9e0dULL,
	0x3636d836adee6c9bULL, 0xa6a6a2a6590451ffULL, 0xd2d26fd2debdb90cULL, 0xf5f5f3f5fb06f70eULL,
	0x7979f979ef80f296ULL, 0x6f6fa16f5fcede30ULL, 0x91917e91fcef3f6dULL, 0x52525552aa07a4f8ULL,
	0x60609d6027fdc047ULL, 0xbcbccabc89766535ULL, 0x9b9b569baccd2b37ULL, 0x8e8e028e048c018aULL,
	0xa3a3b6a371155bd2ULL, 0x0c0c300c603c186cULL, 0x7b7bf17bff8af684ULL, 0x3535d435b5e16a80ULL,
	0x1d1d741de8693af5ULL, 0xe0e0a7e05347ddb3ULL, 0xd7d77bd7f6acb321ULL, 0xc2c22fc25eed999cULL,
	0x2e2eb82e6d965c43ULL, 0x4b4b314b627a9629ULL, 0xfefedffea321e15dULL, 0x575741578216aed5ULL,
	0x15155415a8412abdULL, 0x7777c1779fb6eee8ULL, 0x3737dc37a5eb6e92ULL, 0xe5e5b3e57b56d79eULL,
	0x9f9f469f8cd92313ULL, 0xf0f0e7f0d317fd23ULL, 0x4a4a354a6a7f9420ULL, 0xdada4fda9e95a944ULL,
	0x58587d58fa25b0a2ULL, 0xc9c903c906ca8fcfULL, 0x2929a429558d527cULL, 0x0a0a280a5022145aULL,
	0xb1b1feb1e14f7f50ULL, 0xa0a0baa0691a5dc9ULL, 0x6b6bb16b7fdad614ULL, 0x85852e855cab17d9ULL,
	0xbdbdcebd8173673cULL, 0x5d5d695dd234ba8fULL, 0x1010401080502090ULL, 0xf4f4f7f4f303f507ULL,
	0xcbcb0bcb16c08bddULL, 0x3e3ef83eedc67cd3ULL, 0x0505140528110a2dULL, 0x676781671fe6ce78ULL,
	0xe4e4b7e47353d597ULL, 0x27279c2725bb4e02ULL, 0x4141194132588273ULL, 0x8b8b168b2c9d0ba7ULL,
	0xa7a7a6a7510153f6ULL, 0x7d7de97dcf94fab2ULL, 0x95956e95dcfb3749ULL, 0xd8d847d88e9fad56ULL,
	0xfbfbcbfb8b30eb70ULL, 0xeeee9fee2371c1cdULL, 0x7c7ced7cc791f8bbULL, 0x6666856617e3cc71ULL,
	0xdddd53dda68ea77bULL, 0x17175c17b84b2eafULL, 0x4747014702468e45ULL, 0x9e9e429e84dc211aULL,
	0xcaca0fca1ec589d4ULL, 0x2d2db42d75995a58ULL, 0xbfbfc6bf9179632eULL, 0x07071c07381b0e3fULL,
	0xadad8ead012347acULL, 0x5a5a755aea2fb4b0ULL, 0x838336836cb51befULL, 0x3333cc3385ff66b6ULL,
	0x636391633ff2c65cULL, 0x02020802100a0412ULL, 0xaaaa92aa39384993ULL, 0x7171d971afa8e2deULL,
	0xc8c807c80ecf8dc6ULL, 0x19196419c87d32d1ULL, 0x494939497270923bULL, 0xd9d943d9869aaf5fULL,
	0xf2f2eff2c31df931ULL, 0xe3e3abe34b48dba8ULL, 0x5b5b715be22ab6b9ULL, 0x88881a8834920dbcULL,
	0x9a9a529aa4c8293eULL, 0x262698262dbe4c0bULL, 0x3232c8328dfa64bfULL, 0xb0b0fab0e94a7d59ULL,
	0xe9e983e91b6acff2ULL, 0x0f0f3c0f78331e77ULL, 0xd5d573d5e6a6b733ULL, 0x80803a8074ba1df4ULL,
	0xbebec2be997c6127ULL, 0xcdcd13cd26de87ebULL, 0x3434d034bde46889ULL, 0x48483d487a759032ULL,
	0xffffdbffab24e354ULL, 0x7a7af57af78ff48dULL, 0x90907a90f4ea3d64ULL, 0x5f5f615fc23ebe9dULL,
	0x202080201da0403dULL, 0x6868bd6867d5d00fULL, 0x1a1a681ad07234caULL, 0xaeae82ae192c41b7ULL,
	0xb4b4eab4c95e757dULL, 0x54544d549a19a8ceULL, 0x93937693ece53b7fULL, 0x222288220daa442fULL,
	0x64648d6407e9c863ULL, 0xf1f1e3f1db12ff2aULL, 0x7373d173bfa2e6ccULL, 0x12124812905a2482ULL,
	0x40401d403a5d807aULL, 0x0808200840281048ULL, 0xc3c32bc356e89b95ULL, 0xecec97ec337bc5dfULL,
	0xdbdb4bdb9690ab4dULL, 0xa1a1bea1611f5fc0ULL, 0x8d8d0e8d1c830791ULL, 0x3d3df43df5c97ac8ULL,
	0x97976697ccf1335bULL, 0x0000000000000000ULL, 0xcfcf1bcf36d483f9ULL, 0x2b2bac2b4587566eULL,
	0x7676c57697b3ece1ULL, 0x8282328264b019e6ULL, 0xd6d67fd6fea9b128ULL, 0x1b1b6c1bd87736c3ULL,
	0xb5b5eeb5c15b7774ULL, 0xafaf86af112943beULL, 0x6a6ab56a77dfd41dULL, 0x50505d50ba0da0eaULL,
	0x45450945124c8a57ULL, 0xf3f3ebf3cb18fb38ULL, 0x3030c0309df060adULL, 0xefef9bef2b74c3c4ULL,
	0x3f3ffc3fe5c37edaULL, 0x55554955921caac7ULL, 0xa2a2b2a2791059dbULL, 0xeaea8fea0365c9e9ULL,
	0x656589650fecca6aULL, 0xbabad2bab9686903ULL, 0x2f2fbc2f65935e4aULL, 0xc0c027c04ee79d8eULL,
	0xdede5fdebe81a160ULL, 0x1c1c701ce06c38fcULL, 0xfdfdd3fdbb2ee746ULL, 0x4d4d294d52649a1fULL,
	0x92927292e4e03976ULL, 0x7575c9758fbceafaULL, 0x06061806301e0c36ULL, 0x8a8a128a249809aeULL,
	0xb2b2f2b2f940794bULL, 0xe6e6bfe66359d185ULL, 0x0e0e380e70361c7eULL, 0x1f1f7c1ff8633ee7ULL,
	0x6262956237f7c455ULL, 0xd4d477d4eea3b53aULL, 0xa8a89aa829324d81ULL, 0x96966296c4f43152ULL,
	0xf9f9c3f99b3aef62ULL, 0xc5c533c566f697a3ULL, 0x2525942535b14a10ULL, 0x59597959f220b2abULL,
	0x84842a8454ae15d0ULL, 0x7272d572b7a7e4c5ULL, 0x3939e439d5dd72ecULL, 0x4c4c2d4c5a619816ULL,
	0x5e5e655eca3bbc94ULL, 0x7878fd78e785f09fULL, 0x3838e038ddd870e5ULL, 0x8c8c0a8c14860598ULL,
	0xd1d163d1c6b2bf17ULL, 0xa5a5aea5410b57e4ULL, 0xe2e2afe2434dd9a1ULL, 0x616199612ff8c24eULL,
	0xb3b3f6b3f1457b42ULL, 0x2121842115a54234ULL, 0x9c9c4a9c94d62508ULL, 0x1e1e781ef0663ceeULL,
	0x4343114322528661ULL, 0xc7c73bc776fc93b1ULL, 0xfcfcd7fcb32be54fULL, 0x0404100420140824ULL,
	0x51515951b208a2e3ULL, 0x99995e99bcc72f25ULL, 0x6d6da96d4fc4da22ULL, 0x0d0d340d68391a65ULL,
	0xfafacffa8335e979ULL, 0xdfdf5bdfb684a369ULL, 0x7e7ee57ed79bfca9ULL, 0x242490243db44819ULL,
	0x3b3bec3bc5d776feULL, 0xabab96ab313d4b9aULL, 0xcece1fce3ed181f0ULL, 0x1111441188552299ULL,
	0x8f8f068f0c890383ULL, 0x4e4e254e4a6b9c04ULL, 0xb7b7e6b7d1517366ULL, 0xebeb8beb0b60cbe0ULL,
	0x3c3cf03cfdcc78c1ULL, 0x81813e817cbf1ffdULL, 0x94946a94d4fe3540ULL, 0xf7f7fbf7eb0cf31cULL,
	0xb9b9deb9a1676f18ULL, 0x13134c13985f268bULL, 0x2c2cb02c7d9c5851ULL, 0xd3d36bd3d6b8bb05ULL,
	0xe7e7bbe76b5cd38cULL, 0x6e6ea56e57cbdc39ULL, 0xc4c437c46ef395aaULL, 0x03030c03180f061bULL,
	0x565645568a13acdcULL, 0x44440d441a49885eULL, 0x7f7fe17fdf9efea0ULL, 0xa9a99ea921374f88ULL,
	0x2a2aa82a4d825467ULL, 0xbbbbd6bbb16d6b0aULL, 0xc1c123c146e29f87ULL, 0x53535153a202a6f1ULL,
	0xdcdc57dcae8ba572ULL, 0x0b0b2c0b58271653ULL, 0x9d9d4e9d9cd32701ULL, 0x6c6cad6c47c1d82bULL,
	0x3131c43195f562a4ULL, 0x7474cd7487b9e8f3ULL, 0xf6f6fff6e309f115ULL, 0x464605460a438c4cULL,
	0xacac8aac092645a5ULL, 0x89891e893c970fb5ULL, 0x14145014a04428b4ULL, 0xe1e1a3e15b42dfbaULL,
	0x16165816b04e2ca6ULL, 0x3a3ae83acdd274f7ULL, 0x6969b9696fd0d206ULL, 0x09092409482d1241ULL,
	0x7070dd70a7ade0d7ULL, 0xb6b6e2b6d954716fULL, 0xd0d067d0ceb7bd1eULL, 0xeded93ed3b7ec7d6ULL,
	0xcccc17cc2edb85e2ULL, 0x424215422a578468ULL, 0x98985a98b4c22d2cULL, 0xa4a4aaa4490e55edULL,
	0x2828a0285d885075ULL, 0x5c5c6d5cda31b886ULL, 0xf8f8c7f8933fed6bULL, 0x8686228644a411c2ULL,
};
static const sxu64 aWhirlRC[10] = {
	0x1823c6e887b8014fULL, 0x36a6d2f5796f9152ULL,
	0x60bc9b8ea30c7b35ULL, 0x1de0d7c22e4bfe57ULL,
	0x157737e59ff04adaULL, 0x58c9290ab1a06b85ULL,
	0xbd5d10f4cb3e0567ULL, 0xe427418ba77d95d8ULL,
	0xfbee7c66dd17479eULL, 0xca2dbf07ad5a8333ULL,
};

#define WHIRL_ROTR(X,N) (((X) >> (N)) | ((X) << (64 - (N))))
static sxu64 WhirlGet64Be(const unsigned char *z)
{
	return ((sxu64)z[0] << 56) | ((sxu64)z[1] << 48) | ((sxu64)z[2] << 40) | ((sxu64)z[3] << 32)
	     | ((sxu64)z[4] << 24) | ((sxu64)z[5] << 16) | ((sxu64)z[6] << 8) | (sxu64)z[7];
}
/* One round of W on an eight-row state: gamma (the S-box), pi (column j shifted
 * down by j), theta (each row times the circulant matrix) -- all three folded
 * into aWhirlT0 and its rotations -- then sigma, the round key. */
static void WhirlRound(const sxu64 *pIn,const sxu64 *pKey,sxu64 *pOut)
{
	int i,k;
	for( i = 0 ; i < 8 ; i++ ){
		sxu64 v = aWhirlT0[(pIn[i] >> 56) & 0xff];
		for( k = 1 ; k < 8 ; k++ ){
			v ^= WHIRL_ROTR(aWhirlT0[(pIn[(i - k) & 7] >> (56 - 8*k)) & 0xff],8*k);
		}
		pOut[i] = v ^ pKey[i];
	}
}
static void WhirlpoolBlock(WhirlpoolContext *pCtx,const unsigned char *block)
{
	sxu64 m[8],K[8],st[8],t[8],rc[8];
	int i,r;
	for( i = 0 ; i < 8 ; i++ ){
		m[i] = WhirlGet64Be(&block[8*i]);
		K[i] = pCtx->hash[i];
		st[i] = m[i] ^ K[i];
		rc[i] = 0;
	}
	for( r = 0 ; r < 10 ; r++ ){
		rc[0] = aWhirlRC[r];
		WhirlRound(K,rc,t);
		SyMemcpy((const void *)t,(void *)K,sizeof(K));
		WhirlRound(st,K,t);
		SyMemcpy((const void *)t,(void *)st,sizeof(st));
	}
	for( i = 0 ; i < 8 ; i++ ){
		pCtx->hash[i] ^= st[i] ^ m[i];
	}
}
PH7_PRIVATE void WhirlpoolInit(WhirlpoolContext *pCtx)
{
	SyZero(pCtx,sizeof(*pCtx));
}
PH7_PRIVATE void WhirlpoolUpdate(WhirlpoolContext *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 64 - pCtx->nIndex;
		if( n > len ){
			n = len;
		}
		SyMemcpy((const void *)data,(void *)&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n;
		data += n;
		len -= n;
		if( pCtx->nIndex == 64 ){
			WhirlpoolBlock(pCtx,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void WhirlpoolFinal(WhirlpoolContext *pCtx,unsigned char *digest)
{
	sxu64 nHi = pCtx->nLen >> 61, nLo = pCtx->nLen << 3;  /* the bit count */
	int i;
	pCtx->buffer[pCtx->nIndex++] = 0x80;
	if( pCtx->nIndex > 32 ){
		SyZero(&pCtx->buffer[pCtx->nIndex],64 - pCtx->nIndex);
		WhirlpoolBlock(pCtx,pCtx->buffer);
		pCtx->nIndex = 0;
	}
	SyZero(&pCtx->buffer[pCtx->nIndex],64 - pCtx->nIndex);
	SxPut64Be(&pCtx->buffer[48],nHi);
	SxPut64Be(&pCtx->buffer[56],nLo);
	WhirlpoolBlock(pCtx,pCtx->buffer);
	for( i = 0 ; i < 8 ; i++ ){
		SxPut64Be(&digest[8*i],pCtx->hash[i]);
	}
}
/* Tiger's four S-boxes, aTigerT[0..1023] = t1|t2|t3|t4, made by the authors'
 * own generation procedure: every byte column of a 4x256 identity table is
 * shuffled by the state of Tiger's compression function (3 passes) run over
 * the 64-byte seed "Tiger - A Fast New Hash Function, by Ross Anderson and Eli
 * Biham", five times through. Generated once, offline, and checked against the
 * published t1[0] = 0x02AAB17CF7E90C5E. */
static const sxu64 aTigerT[1024] = {
	0x02aab17cf7e90c5eULL, 0xac424b03e243a8ecULL, 0x72cd5be30dd5fcd3ULL, 0x6d019b93f6f97f3aULL,
	0xcd9978ffd21f9193ULL, 0x7573a1c9708029e2ULL, 0xb164326b922a83c3ULL, 0x46883eee04915870ULL,
	0xeaace3057103ece6ULL, 0xc54169b808a3535cULL, 0x4ce754918ddec47cULL, 0x0aa2f4dfdc0df40cULL,
	0x10b76f18a74dbefaULL, 0xc6ccb6235ad1ab6aULL, 0x13726121572fe2ffULL, 0x1a488c6f199d921eULL,
	0x4bc9f9f4da0007caULL, 0x26f5e6f6e85241c7ULL, 0x859079dbea5947b6ULL, 0x4f1885c5c99e8c92ULL,
	0xd78e761ea96f864bULL, 0x8e36428c52b5c17dULL, 0x69cf6827373063c1ULL, 0xb607c93d9bb4c56eULL,
	0x7d820e760e76b5eaULL, 0x645c9cc6f07fdc42ULL, 0xbf38a078243342e0ULL, 0x5f6b343c9d2e7d04ULL,
	0xf2c28aeb600b0ec6ULL, 0x6c0ed85f7254bcacULL, 0x71592281a4db4fe5ULL, 0x1967fa69ce0fed9fULL,
	0xfd5293f8b96545dbULL, 0xc879e9d7f2a7600bULL, 0x860248920193194eULL, 0xa4f9533b2d9cc0b3ULL,
	0x9053836c15957613ULL, 0xdb6dcf8afc357bf1ULL, 0x18beea7a7a370f57ULL, 0x037117ca50b99066ULL,
	0x6ab30a9774424a35ULL, 0xf4e92f02e325249bULL, 0x7739db07061ccae1ULL, 0xd8f3b49ceca42a05ULL,
	0xbd56be3f51382f73ULL, 0x45faed5843b0bb28ULL, 0x1c813d5c11bf1f83ULL, 0x8af0e4b6d75fa169ULL,
	0x33ee18a487ad9999ULL, 0x3c26e8eab1c94410ULL, 0xb510102bc0a822f9ULL, 0x141eef310ce6123bULL,
	0xfc65b90059ddb154ULL, 0xe0158640c5e0e607ULL, 0x884e079826c3a3cfULL, 0x930d0d9523c535fdULL,
	0x35638d754e9a2b00ULL, 0x4085fccf40469dd5ULL, 0xc4b17ad28be23a4cULL, 0xcab2f0fc6a3e6a2eULL,
	0x2860971a6b943fcdULL, 0x3dde6ee212e30446ULL, 0x6222f32ae01765aeULL, 0x5d550bb5478308feULL,
	0xa9efa98da0eda22aULL, 0xc351a71686c40da7ULL, 0x1105586d9c867c84ULL, 0xdcffee85fda22853ULL,
	0xccfbd0262c5eef76ULL, 0xbaf294cb8990d201ULL, 0xe69464f52afad975ULL, 0x94b013afdf133e14ULL,
	0x06a7d1a32823c958ULL, 0x6f95fe5130f61119ULL, 0xd92ab34e462c06c0ULL, 0xed7bde33887c71d2ULL,
	0x79746d6e6518393eULL, 0x5ba419385d713329ULL, 0x7c1ba6b948a97564ULL, 0x31987c197bfdac67ULL,
	0xde6c23c44b053d02ULL, 0x581c49fed002d64dULL, 0xdd474d6338261571ULL, 0xaa4546c3e473d062ULL,
	0x928fce349455f860ULL, 0x48161bbacaab94d9ULL, 0x63912430770e6f68ULL, 0x6ec8a5e602c6641cULL,
	0x87282515337ddd2bULL, 0x2cda6b42034b701bULL, 0xb03d37c181cb096dULL, 0xe108438266c71c6fULL,
	0x2b3180c7eb51b255ULL, 0xdf92b82f96c08bbcULL, 0x5c68c8c0a632f3baULL, 0x5504cc861c3d0556ULL,
	0xabbfa4e55fb26b8fULL, 0x41848b0ab3baceb4ULL, 0xb334a273aa445d32ULL, 0xbca696f0a85ad881ULL,
	0x24f6ec65b528d56cULL, 0x0ce1512e90f4524aULL, 0x4e9dd79d5506d35aULL, 0x258905fac6ce9779ULL,
	0x2019295b3e109b33ULL, 0xf8a9478b73a054ccULL, 0x2924f2f934417eb0ULL, 0x3993357d536d1bc4ULL,
	0x38a81ac21db6ff8bULL, 0x47c4fbf17d6016bfULL, 0x1e0faadd7667e3f5ULL, 0x7abcff62938beb96ULL,
	0xa78dad948fc179c9ULL, 0x8f1f98b72911e50dULL, 0x61e48eae27121a91ULL, 0x4d62f7ad31859808ULL,
	0xeceba345ef5ceaebULL, 0xf5ceb25ebc9684ceULL, 0xf633e20cb7f76221ULL, 0xa32cdf06ab8293e4ULL,
	0x985a202ca5ee2ca4ULL, 0xcf0b8447cc8a8fb1ULL, 0x9f765244979859a3ULL, 0xa8d516b1a1240017ULL,
	0x0bd7ba3ebb5dc726ULL, 0xe54bca55b86adb39ULL, 0x1d7a3afd6c478063ULL, 0x519ec608e7669eddULL,
	0x0e5715a2d149aa23ULL, 0x177d4571848ff194ULL, 0xeeb55f3241014c22ULL, 0x0f5e5ca13a6e2ec2ULL,
	0x8029927b75f5c361ULL, 0xad139fabc3d6e436ULL, 0x0d5df1a94ccf402fULL, 0x3e8bd948bea5dfc8ULL,
	0xa5a0d357bd3ff77eULL, 0xa2d12e251f74f645ULL, 0x66fd9e525e81a082ULL, 0x2e0c90ce7f687a49ULL,
	0xc2e8bcbeba973bc5ULL, 0x000001bce509745fULL, 0x423777bbe6dab3d6ULL, 0xd1661c7eaef06eb5ULL,
	0xa1781f354daacfd8ULL, 0x2d11284a2b16affcULL, 0xf1fc4f67fa891d1fULL, 0x73ecc25dcb920adaULL,
	0xae610c22c2a12651ULL, 0x96e0a810d356b78aULL, 0x5a9a381f2fe7870fULL, 0xd5ad62ede94e5530ULL,
	0xd225e5e8368d1427ULL, 0x65977b70c7af4631ULL, 0x99f889b2de39d74fULL, 0x233f30bf54e1d143ULL,
	0x9a9675d3d9a63c97ULL, 0x5470554ff334f9a8ULL, 0x166acb744a4f5688ULL, 0x70c74caab2e4aeadULL,
	0xf0d091646f294d12ULL, 0x57b82a89684031d1ULL, 0xefd95a5a61be0b6bULL, 0x2fbd12e969f2f29aULL,
	0x9bd37013feff9fe8ULL, 0x3f9b0404d6085a06ULL, 0x4940c1f3166cfe15ULL, 0x09542c4dcdf3defbULL,
	0xb4c5218385cd5ce3ULL, 0xc935b7dc4462a641ULL, 0x3417f8a68ed3b63fULL, 0xb80959295b215b40ULL,
	0xf99cdaef3b8c8572ULL, 0x018c0614f8fcb95dULL, 0x1b14accd1a3acdf3ULL, 0x84d471f200bb732dULL,
	0xc1a3110e95e8da16ULL, 0x430a7220bf1a82b8ULL, 0xb77e090d39df210eULL, 0x5ef4bd9f3cd05e9dULL,
	0x9d4ff6da7e57a444ULL, 0xda1d60e183d4a5f8ULL, 0xb287c38417998e47ULL, 0xfe3edc121bb31886ULL,
	0xc7fe3ccc980ccbefULL, 0xe46fb590189bfd03ULL, 0x3732fd469a4c57dcULL, 0x7ef700a07cf1ad65ULL,
	0x59c64468a31d8859ULL, 0x762fb0b4d45b61f6ULL, 0x155baed099047718ULL, 0x68755e4c3d50baa6ULL,
	0xe9214e7f22d8b4dfULL, 0x2addbf532eac95f4ULL, 0x32ae3909b4bd0109ULL, 0x834df537b08e3450ULL,
	0xfa209da84220728dULL, 0x9e691d9b9efe23f7ULL, 0x0446d288c4ae8d7fULL, 0x7b4cc524e169785bULL,
	0x21d87f0135ca1385ULL, 0xcebb400f137b8aa5ULL, 0x272e2b66580796beULL, 0x3612264125c2b0deULL,
	0x057702bdad1efbb2ULL, 0xd4babb8eacf84be9ULL, 0x91583139641bc67bULL, 0x8bdc2de08036e024ULL,
	0x603c8156f49f68edULL, 0xf7d236f7dbef5111ULL, 0x9727c4598ad21e80ULL, 0xa08a0896670a5fd7ULL,
	0xcb4a8f4309eba9cbULL, 0x81af564b0f7036a1ULL, 0xc0b99aa778199abdULL, 0x959f1ec83fc8e952ULL,
	0x8c505077794a81b9ULL, 0x3acaaf8f056338f0ULL, 0x07b43f50627a6778ULL, 0x4a44ab49f5eccc77ULL,
	0x3bc3d6e4b679ee98ULL, 0x9cc0d4d1cf14108cULL, 0x4406c00b206bc8a0ULL, 0x82a18854c8d72d89ULL,
	0x67e366b35c3c432cULL, 0xb923dd61102b37f2ULL, 0x56ab2779d884271dULL, 0xbe83e1b0ff1525afULL,
	0xfb7c65d4217e49a9ULL, 0x6bdbe0e76d48e7d4ULL, 0x08df828745d9179eULL, 0x22ea6a9add53bd34ULL,
	0xe36e141c5622200aULL, 0x7f805d1b8cb750eeULL, 0xafe5c7a59f58e837ULL, 0xe27f996a4fb1c23cULL,
	0xd3867dfb0775f0d0ULL, 0xd0e673de6e88891aULL, 0x123aeb9eafb86c25ULL, 0x30f1d5d5c145b895ULL,
	0xbb434a2dee7269e7ULL, 0x78cb67ecf931fa38ULL, 0xf33b0372323bbf9cULL, 0x52d66336fb279c74ULL,
	0x505f33ac0afb4eaaULL, 0xe8a5cd99a2cce187ULL, 0x534974801e2d30bbULL, 0x8d2d5711d5876d90ULL,
	0x1f1a412891bc038eULL, 0xd6e2e71d82e56648ULL, 0x74036c3a497732b7ULL, 0x89b67ed96361f5abULL,
	0xffed95d8f1ea02a2ULL, 0xe72b3bd61464d43dULL, 0xa6300f170bdc4820ULL, 0xebc18760ed78a77aULL,
	0xe6a6be5a05a12138ULL, 0xb5a122a5b4f87c98ULL, 0x563c6089140b6990ULL, 0x4c46cb2e391f5dd5ULL,
	0xd932addbc9b79434ULL, 0x08ea70e42015aff5ULL, 0xd765a6673e478cf1ULL, 0xc4fb757eab278d99ULL,
	0xdf11c6862d6e0692ULL, 0xddeb84f10d7f3b16ULL, 0x6f2ef604a665ea04ULL, 0x4a8e0f0ff0e0dfb3ULL,
	0xa5edeef83dbcba51ULL, 0xfc4f0a2a0ea4371eULL, 0xe83e1da85cb38429ULL, 0xdc8ff882ba1b1ce2ULL,
	0xcd45505e8353e80dULL, 0x18d19a00d4db0717ULL, 0x34a0cfeda5f38101ULL, 0x0be77e518887caf2ULL,
	0x1e341438b3c45136ULL, 0xe05797f49089ccf9ULL, 0xffd23f9df2591d14ULL, 0x543dda228595c5cdULL,
	0x661f81fd99052a33ULL, 0x8736e641db0f7b76ULL, 0x15227725418e5307ULL, 0xe25f7f46162eb2faULL,
	0x48a8b2126c13d9feULL, 0xafdc541792e76eeaULL, 0x03d912bfc6d1898fULL, 0x31b1aafa1b83f51bULL,
	0xf1ac2796e42ab7d9ULL, 0x40a3a7d7fcd2ebacULL, 0x1056136d0afbbcc5ULL, 0x7889e1dd9a6d0c85ULL,
	0xd33525782a7974aaULL, 0xa7e25d09078ac09bULL, 0xbd4138b3eac6edd0ULL, 0x920abfbe71eb9e70ULL,
	0xa2a5d0f54fc2625cULL, 0xc054e36b0b1290a3ULL, 0xf6dd59ff62fe932bULL, 0x3537354511a8ac7dULL,
	0xca845e9172fadcd4ULL, 0x84f82b60329d20dcULL, 0x79c62ce1cd672f18ULL, 0x8b09a2add124642cULL,
	0xd0c1e96a19d9e726ULL, 0x5a786a9b4ba9500cULL, 0x0e020336634c43f3ULL, 0xc17b474aeb66d822ULL,
	0x6a731ae3ec9baac2ULL, 0x8226667ae0840258ULL, 0x67d4567691caeca5ULL, 0x1d94155c4875adb5ULL,
	0x6d00fd985b813fdfULL, 0x51286efcb774cd06ULL, 0x5e8834471fa744afULL, 0xf72ca0aee761ae2eULL,
	0xbe40e4cdaee8e09aULL, 0xe9970bbb5118f665ULL, 0x726e4beb33df1964ULL, 0x703b000729199762ULL,
	0x4631d816f5ef30a7ULL, 0xb880b5b51504a6beULL, 0x641793c37ed84b6cULL, 0x7b21ed77f6e97d96ULL,
	0x776306312ef96b73ULL, 0xae528948e86ff3f4ULL, 0x53dbd7f286a3f8f8ULL, 0x16cadce74cfc1063ULL,
	0x005c19bdfa52c6ddULL, 0x68868f5d64d46ad3ULL, 0x3a9d512ccf1e186aULL, 0x367e62c2385660aeULL,
	0xe359e7ea77dcb1d7ULL, 0x526c0773749abe6eULL, 0x735ae5f9d09f734bULL, 0x493fc7cc8a558ba8ULL,
	0xb0b9c1533041ab45ULL, 0x321958ba470a59bdULL, 0x852db00b5f46c393ULL, 0x91209b2bd336b0e5ULL,
	0x6e604f7d659ef19fULL, 0xb99a8ae2782ccb24ULL, 0xccf52ab6c814c4c7ULL, 0x4727d9afbe11727bULL,
	0x7e950d0c0121b34dULL, 0x756f435670ad471fULL, 0xf5add442615a6849ULL, 0x4e87e09980b9957aULL,
	0x2acfa1df50aee355ULL, 0xd898263afd2fd556ULL, 0xc8f4924dd80c8fd6ULL, 0xcf99ca3d754a173aULL,
	0xfe477bacaf91bf3cULL, 0xed5371f6d690c12dULL, 0x831a5c285e687094ULL, 0xc5d3c90a3708a0a4ULL,
	0x0f7f903717d06580ULL, 0x19f9bb13b8fdf27fULL, 0xb1bd6f1b4d502843ULL, 0x1c761ba38fff4012ULL,
	0x0d1530c4e2e21f3bULL, 0x8943ce69a7372c8aULL, 0xe5184e11feb5ce66ULL, 0x618bdb80bd736621ULL,
	0x7d29bad68b574d0bULL, 0x81bb613e25e6fe5bULL, 0x071c9c10bc07913fULL, 0xc7beeb7909ac2d97ULL,
	0xc3e58d353bc5d757ULL, 0xeb017892f38f61e8ULL, 0xd4effb9c9b1cc21aULL, 0x99727d26f494f7abULL,
	0xa3e063a2956b3e03ULL, 0x9d4a8b9a4aa09c30ULL, 0x3f6ab7d500090fb4ULL, 0x9cc0f2a057268ac0ULL,
	0x3dee9d2dedbf42d1ULL, 0x330f49c87960a972ULL, 0xc6b2720287421b41ULL, 0x0ac59ec07c00369cULL,
	0xef4eac49cb353425ULL, 0xf450244eef0129d8ULL, 0x8acc46e5caf4deb6ULL, 0x2ffeab63989263f7ULL,
	0x8f7cb9fe5d7a4578ULL, 0x5bd8f7644e634635ULL, 0x427a7315bf2dc900ULL, 0x17d0c4aa2125261cULL,
	0x3992486c93518e50ULL, 0xb4cbfee0a2d7d4c3ULL, 0x7c75d6202c5ddd8dULL, 0xdbc295d8e35b6c61ULL,
	0x60b369d302032b19ULL, 0xce42685fdce44132ULL, 0x06f3ddb9ddf65610ULL, 0x8ea4d21db5e148f0ULL,
	0x20b0fce62fcd496fULL, 0x2c1b912358b0ee31ULL, 0xb28317b818f5a308ULL, 0xa89c1e189ca6d2cfULL,
	0x0c6b18576aaadbc8ULL, 0xb65deaa91299fae3ULL, 0xfb2b794b7f1027e7ULL, 0x04e4317f443b5bebULL,
	0x4b852d325939d0a6ULL, 0xd5ae6beefb207ffcULL, 0x309682b281c7d374ULL, 0xbae309a194c3b475ULL,
	0x8cc3f97b13b49f05ULL, 0x98a9422ff8293967ULL, 0x244b16b01076ff7cULL, 0xf8bf571c663d67eeULL,
	0x1f0d6758eee30da1ULL, 0xc9b611d97adeb9b7ULL, 0xb7afd5887b6c57a2ULL, 0x6290ae846b984fe1ULL,
	0x94df4cdeacc1a5fdULL, 0x058a5bd1c5483affULL, 0x63166cc142ba3c37ULL, 0x8db8526eb2f76f40ULL,
	0xe10880036f0d6d4eULL, 0x9e0523c9971d311dULL, 0x45ec2824cc7cd691ULL, 0x575b8359e62382c9ULL,
	0xfa9e400dc4889995ULL, 0xd1823ecb45721568ULL, 0xdafd983b8206082fULL, 0xaa7d29082386a8cbULL,
	0x269fcd4403b87588ULL, 0x1b91f5f728bdd1e0ULL, 0xe4669f39040201f6ULL, 0x7a1d7c218cf04adeULL,
	0x65623c29d79ce5ceULL, 0x2368449096c00bb1ULL, 0xab9bf1879da503baULL, 0xbc23ecb1a458058eULL,
	0x9a58df01bb401eccULL, 0xa070e868a85f143dULL, 0x4ff188307df2239eULL, 0x14d565b41a641183ULL,
	0xee13337452701602ULL, 0x950e3dcf3f285e09ULL, 0x59930254b9c80953ULL, 0x3bf299408930da6dULL,
	0xa955943f53691387ULL, 0xa15edecaa9cb8784ULL, 0x29142127352be9a0ULL, 0x76f0371fff4e7afbULL,
	0x0239f450274f2228ULL, 0xbb073af01d5e868bULL, 0xbfc80571c10e96c1ULL, 0xd267088568222e23ULL,
	0x9671a3d48e80b5b0ULL, 0x55b5d38ae193bb81ULL, 0x693ae2d0a18b04b8ULL, 0x5c48b4ecadd5335fULL,
	0xfd743b194916a1caULL, 0x2577018134be98c4ULL, 0xe77987e83c54a4adULL, 0x28e11014da33e1b9ULL,
	0x270cc59e226aa213ULL, 0x71495f756d1a5f60ULL, 0x9be853fb60afef77ULL, 0xadc786a7f7443dbfULL,
	0x0904456173b29a82ULL, 0x58bc7a66c232bd5eULL, 0xf306558c673ac8b2ULL, 0x41f639c6b6c9772aULL,
	0x216defe99fda35daULL, 0x11640cc71c7be615ULL, 0x93c43694565c5527ULL, 0xea038e6246777839ULL,
	0xf9abf3ce5a3e2469ULL, 0x741e768d0fd312d2ULL, 0x0144b883ced652c6ULL, 0xc20b5a5ba33f8552ULL,
	0x1ae69633c3435a9dULL, 0x97a28ca4088cfdecULL, 0x8824a43c1e96f420ULL, 0x37612fa66eeea746ULL,
	0x6b4cb165f9cf0e5aULL, 0x43aa1c06a0abfb4aULL, 0x7f4dc26ff162796bULL, 0x6cbacc8e54ed9b0fULL,
	0xa6b7ffefd2bb253eULL, 0x2e25bc95b0a29d4fULL, 0x86d6a58bdef1388cULL, 0xded74ac576b6f054ULL,
	0x8030bdbc2b45805dULL, 0x3c81af70e94d9289ULL, 0x3eff6dda9e3100dbULL, 0xb38dc39fdfcc8847ULL,
	0x123885528d17b87eULL, 0xf2da0ed240b1b642ULL, 0x44cefadcd54bf9a9ULL, 0x1312200e433c7ee6ULL,
	0x9ffcc84f3a78c748ULL, 0xf0cd1f72248576bbULL, 0xec6974053638cfe4ULL, 0x2ba7b67c0cec4e4cULL,
	0xac2f4df3e5ce32edULL, 0xcb33d14326ea4c11ULL, 0xa4e9044cc77e58bcULL, 0x5f513293d934fcefULL,
	0x5dc9645506e55444ULL, 0x50de418f317de40aULL, 0x388cb31a69dde259ULL, 0x2db4a83455820a86ULL,
	0x9010a91e84711ae9ULL, 0x4df7f0b7b1498371ULL, 0xd62a2eabc0977179ULL, 0x22fac097aa8d5c0eULL,
	0xf49fcc2ff1daf39bULL, 0x487fd5c66ff29281ULL, 0xe8a30667fcdca83fULL, 0x2c9b4be3d2fcce63ULL,
	0xda3ff74b93fbbbc2ULL, 0x2fa165d2fe70ba66ULL, 0xa103e279970e93d4ULL, 0xbecdec77b0e45e71ULL,
	0xcfb41e723985e497ULL, 0xb70aaa025ef75017ULL, 0xd42309f03840b8e0ULL, 0x8efc1ad035898579ULL,
	0x96c6920be2b2abc5ULL, 0x66af4163375a9172ULL, 0x2174abdcca7127fbULL, 0xb33ccea64a72ff41ULL,
	0xf04a4933083066a5ULL, 0x8d970acdd7289af5ULL, 0x8f96e8e031c8c25eULL, 0xf3fec02276875d47ULL,
	0xec7bf310056190ddULL, 0xf5adb0aebb0f1491ULL, 0x9b50f8850fd58892ULL, 0x4975488358b74de8ULL,
	0xa3354ff691531c61ULL, 0x0702bbe481d2c6eeULL, 0x89fb24057deded98ULL, 0xac3075138596e902ULL,
	0x1d2d3580172772edULL, 0xeb738fc28e6bc30dULL, 0x5854ef8f63044326ULL, 0x9e5c52325add3bbeULL,
	0x90aa53cf325c4623ULL, 0xc1d24d51349dd067ULL, 0x2051cfeea69ea624ULL, 0x13220f0a862e7e4fULL,
	0xce39399404e04864ULL, 0xd9c42ca47086fcb7ULL, 0x685ad2238a03e7ccULL, 0x066484b2ab2ff1dbULL,
	0xfe9d5d70efbf79ecULL, 0x5b13b9dd9c481854ULL, 0x15f0d475ed1509adULL, 0x0bebcd060ec79851ULL,
	0xd58c6791183ab7f8ULL, 0xd1187c5052f3eee4ULL, 0xc95d1192e54e82ffULL, 0x86eea14cb9ac6ca2ULL,
	0x3485beb153677d5dULL, 0xdd191d781f8c492aULL, 0xf60866baa784ebf9ULL, 0x518f643ba2d08c74ULL,
	0x8852e956e1087c22ULL, 0xa768cb8dc410ae8dULL, 0x38047726bfec8e1aULL, 0xa67738b4cd3b45aaULL,
	0xad16691cec0dde19ULL, 0xc6d4319380462e07ULL, 0xc5a5876d0ba61938ULL, 0x16b9fa1fa58fd840ULL,
	0x188ab1173ca74f18ULL, 0xabda2f98c99c021fULL, 0x3e0580ab134ae816ULL, 0x5f3b05b773645abbULL,
	0x2501a2be5575f2f6ULL, 0x1b2f74004e7e8ba9ULL, 0x1cd7580371e8d953ULL, 0x7f6ed89562764e30ULL,
	0xb15926ff596f003dULL, 0x9f65293da8c5d6b9ULL, 0x6ecef04dd690f84cULL, 0x4782275fff33af88ULL,
	0xe41433083f820801ULL, 0xfd0dfe409a1af9b5ULL, 0x4325a3342cdb396bULL, 0x8ae77e62b301b252ULL,
	0xc36f9e9f6655615aULL, 0x85455a2d92d32c09ULL, 0xf2c7dea949477485ULL, 0x63cfb4c133a39ebaULL,
	0x83b040cc6ebc5462ULL, 0x3b9454c8fdb326b0ULL, 0x56f56a9e87ffd78cULL, 0x2dc2940d99f42bc6ULL,
	0x98f7df096b096e2dULL, 0x19a6e01e3ad852bfULL, 0x42a99ccbdbd4b40bULL, 0xa59998af45e9c559ULL,
	0x366295e807d93186ULL, 0x6b48181bfaa1f773ULL, 0x1fec57e2157a0a1dULL, 0x4667446af6201ad5ULL,
	0xe615ebcacfb0f075ULL, 0xb8f31f4f68290778ULL, 0x22713ed6ce22d11eULL, 0x3057c1a72ec3c93bULL,
	0xcb46acc37c3f1f2fULL, 0xdbb893fd02aaf50eULL, 0x331fd92e600b9fcfULL, 0xa498f96148ea3ad6ULL,
	0xa8d8426e8b6a83eaULL, 0xa089b274b7735cdcULL, 0x87f6b3731e524a11ULL, 0x118808e5cbc96749ULL,
	0x9906e4c7b19bd394ULL, 0xafed7f7e9b24a20cULL, 0x6509eadeeb3644a7ULL, 0x6c1ef1d3e8ef0edeULL,
	0xb9c97d43e9798fb4ULL, 0xa2f2d784740c28a3ULL, 0x7b8496476197566fULL, 0x7a5be3e6b65f069dULL,
	0xf96330ed78be6f10ULL, 0xeee60de77a076a15ULL, 0x2b4bee4aa08b9bd0ULL, 0x6a56a63ec7b8894eULL,
	0x02121359ba34fef4ULL, 0x4cbf99f8283703fcULL, 0x398071350caf30c8ULL, 0xd0a77a89f017687aULL,
	0xf1c1a9eb9e423569ULL, 0x8c7976282dee8199ULL, 0x5d1737a5dd1f7abdULL, 0x4f53433c09a9fa80ULL,
	0xfa8b0c53df7ca1d9ULL, 0x3fd9dcbc886ccb77ULL, 0xc040917ca91b4720ULL, 0x7dd00142f9d1dcdfULL,
	0x8476fc1d4f387b58ULL, 0x23f8e7c5f3316503ULL, 0x032a2244e7e37339ULL, 0x5c87a5d750f5a74bULL,
	0x082b4cc43698992eULL, 0xdf917becb858f63cULL, 0x3270b8fc5bf86ddaULL, 0x10ae72bb29b5dd76ULL,
	0x576ac94e7700362bULL, 0x1ad112dac61efb8fULL, 0x691bc30ec5faa427ULL, 0xff246311cc327143ULL,
	0x3142368e30e53206ULL, 0x71380e31e02ca396ULL, 0x958d5c960aad76f1ULL, 0xf8d6f430c16da536ULL,
	0xc8ffd13f1be7e1d2ULL, 0x7578ae66004ddbe1ULL, 0x05833f01067be646ULL, 0xbb34b5ad3bfe586dULL,
	0x095f34c9a12b97f0ULL, 0x247ab64525d60ca8ULL, 0xdcdbc6f3017477d1ULL, 0x4a2e14d4decad24dULL,
	0xbdb5e6d9be0a1eebULL, 0x2a7e70f7794301abULL, 0xdef42d8a270540fdULL, 0x01078ec0a34c22c1ULL,
	0xe5de511af4c16387ULL, 0x7ebb3a52bd9a330aULL, 0x77697857aa7d6435ULL, 0x004e831603ae4c32ULL,
	0xe7a21020ad78e312ULL, 0x9d41a70c6ab420f2ULL, 0x28e06c18ea1141e6ULL, 0xd2b28cbd984f6b28ULL,
	0x26b75f6c446e9d83ULL, 0xba47568c4d418d7fULL, 0xd80badbfe6183d8eULL, 0x0e206d7f5f166044ULL,
	0xe258a43911cbca3eULL, 0x723a1746b21dc0bcULL, 0xc7caa854f5d7cdd3ULL, 0x7cac32883d261d9cULL,
	0x7690c26423ba942cULL, 0x17e55524478042b8ULL, 0xe0be477656a2389fULL, 0x4d289b5e67ab2da0ULL,
	0x44862b9c8fbbfd31ULL, 0xb47cc8049d141365ULL, 0x822c1b362b91c793ULL, 0x4eb14655fb13dfd8ULL,
	0x1ecbba0714e2a97bULL, 0x6143459d5cde5f14ULL, 0x53a8fbf1d5f0ac89ULL, 0x97ea04d81c5e5b00ULL,
	0x622181a8d4fdb3f3ULL, 0xe9bcd341572a1208ULL, 0x1411258643cce58aULL, 0x9144c5fea4c6e0a4ULL,
	0x0d33d06565cf620fULL, 0x54a48d489f219ca1ULL, 0xc43e5eac6d63c821ULL, 0xa9728b3a72770dafULL,
	0xd7934e7b20df87efULL, 0xe35503b61a3e86e5ULL, 0xcae321fbc819d504ULL, 0x129a50b3ac60bfa6ULL,
	0xcd5e68ea7e9fb6c3ULL, 0xb01c90199483b1c7ULL, 0x3de93cd5c295376cULL, 0xaed52edf2ab9ad13ULL,
	0x2e60f512c0a07884ULL, 0xbc3d86a3e36210c9ULL, 0x35269d9b163951ceULL, 0x0c7d6e2ad0cdb5faULL,
	0x59e86297d87f5733ULL, 0x298ef221898db0e7ULL, 0x55000029d1a5aa7eULL, 0x8bc08ae1b5061b45ULL,
	0xc2c31c2b6c92703aULL, 0x94cc596baf25ef42ULL, 0x0a1d73db22540456ULL, 0x04b6a0f9d9c4179aULL,
	0xeffdafa2ae3d3c60ULL, 0xf7c8075bb49496c4ULL, 0x9cc5c7141d1cd4e3ULL, 0x78bd1638218e5534ULL,
	0xb2f11568f850246aULL, 0xedfabcfa9502bc29ULL, 0x796ce5f2da23051bULL, 0xaae128b0dc93537cULL,
	0x3a493da0ee4b29aeULL, 0xb5df6b2c416895d7ULL, 0xfcabbd25122d7f37ULL, 0x70810b58105dc4b1ULL,
	0xe10fdd37f7882a90ULL, 0x524dcab5518a3f5cULL, 0x3c9e85878451255bULL, 0x4029828119bd34e2ULL,
	0x74a05b6f5d3ceccbULL, 0xb610021542e13ecaULL, 0x0ff979d12f59e2acULL, 0x6037da27e4f9cc50ULL,
	0x5e92975a0df1847dULL, 0xd66de190d3e623feULL, 0x5032d6b87b568048ULL, 0x9a36b7ce8235216eULL,
	0x80272a7a24f64b4aULL, 0x93efed8b8c6916f7ULL, 0x37ddbff44cce1555ULL, 0x4b95db5d4b99bd25ULL,
	0x92d3fda169812fc0ULL, 0xfb1a4a9a90660bb6ULL, 0x730c196946a4b9b2ULL, 0x81e289aa7f49da68ULL,
	0x64669a0f83b1a05fULL, 0x27b3ff7d9644f48bULL, 0xcc6b615c8db675b3ULL, 0x674f20b9bcebbe95ULL,
	0x6f31238275655982ULL, 0x5ae488713e45cf05ULL, 0xbf619f9954c21157ULL, 0xeabac46040a8eae9ULL,
	0x454c6fe9f2c0c1cdULL, 0x419cf6496412691cULL, 0xd3dc3bef265b0f70ULL, 0x6d0e60f5c3578a9eULL,
	0x5b0e608526323c55ULL, 0x1a46c1a9fa1b59f5ULL, 0xa9e245a17c4c8ffaULL, 0x65ca5159db2955d7ULL,
	0x05db0a76ce35afc2ULL, 0x81eac77ea9113d45ULL, 0x528ef88ab6ac0a0dULL, 0xa09ea253597be3ffULL,
	0x430ddfb3ac48cd56ULL, 0xc4b3a67af45ce46fULL, 0x4ececfd8fbe2d05eULL, 0x3ef56f10b39935f0ULL,
	0x0b22d6829cd619c6ULL, 0x17fd460a74df2069ULL, 0x6cf8cc8e8510ed40ULL, 0xd6c824bf3a6ecaa7ULL,
	0x61243d581a817049ULL, 0x048bacb6bbc163a2ULL, 0xd9a38ac27d44cc32ULL, 0x7fddff5baaf410abULL,
	0xad6d495aa804824bULL, 0xe1a6a74f2d8c9f94ULL, 0xd4f7851235dee8e3ULL, 0xfd4b7f886540d893ULL,
	0x247c20042aa4bfdaULL, 0x096ea1c517d1327cULL, 0xd56966b4361a6685ULL, 0x277da5c31221057dULL,
	0x94d59893a43acff7ULL, 0x64f0c51ccdc02281ULL, 0x3d33bcc4ff6189dbULL, 0xe005cb184ce66af1ULL,
	0xff5ccd1d1db99beaULL, 0xb0b854a7fe42980fULL, 0x7bd46a6a718d4b9fULL, 0xd10fa8cc22a5fd8cULL,
	0xd31484952be4bd31ULL, 0xc7fa975fcb243847ULL, 0x4886ed1e5846c407ULL, 0x28cddb791eb70b04ULL,
	0xc2b00be2f573417fULL, 0x5c9590452180f877ULL, 0x7a6bddfff370eb00ULL, 0xce509e38d6d9d6a4ULL,
	0xebeb0f00647fa702ULL, 0x1dcc06cf76606f06ULL, 0xe4d9f28ba286ff0aULL, 0xd85a305dc918c262ULL,
	0x475b1d8732225f54ULL, 0x2d4fb51668ccb5feULL, 0xa679b9d9d72bba20ULL, 0x53841c0d912d43a5ULL,
	0x3b7eaa48bf12a4e8ULL, 0x781e0e47f22f1ddfULL, 0xeff20ce60ab50973ULL, 0x20d261d19dffb742ULL,
	0x16a12b03062a2e39ULL, 0x1960eb2239650495ULL, 0x251c16fed50eb8b8ULL, 0x9ac0c330f826016eULL,
	0xed152665953e7671ULL, 0x02d63194a6369570ULL, 0x5074f08394b1c987ULL, 0x70ba598c90b25ce1ULL,
	0x794a15810b9742f6ULL, 0x0d5925e9fcaf8c6cULL, 0x3067716cd868744eULL, 0x910ab077e8d7731bULL,
	0x6a61bbdb5ac42f61ULL, 0x93513efbf0851567ULL, 0xf494724b9e83e9d5ULL, 0xe887e1985c09648dULL,
	0x34b1d3c675370cfdULL, 0xdc35e433bc0d255dULL, 0xd0aab84234131be0ULL, 0x08042a50b48b7eafULL,
	0x9997c4ee44a3ab35ULL, 0x829a7b49201799d0ULL, 0x263b8307b7c54441ULL, 0x752f95f4fd6a6ca6ULL,
	0x927217402c08c6e5ULL, 0x2a8ab754a795d9eeULL, 0xa442f7552f72943dULL, 0x2c31334e19781208ULL,
	0x4fa98d7ceaee6291ULL, 0x55c3862f665db309ULL, 0xbd0610175d53b1f3ULL, 0x46fe6cb840413f27ULL,
	0x3fe03792df0cfa59ULL, 0xcfe700372eb85e8fULL, 0xa7be29e7adbce118ULL, 0xe544ee5cde8431ddULL,
	0x8a781b1b41f1873eULL, 0xa5c94c78a0d2f0e7ULL, 0x39412e2877b60728ULL, 0xa1265ef3afc9a62cULL,
	0xbcc2770c6a2506c5ULL, 0x3ab66dd5dce1ce12ULL, 0xe65499d04a675b37ULL, 0x7d8f523481bfd216ULL,
	0x0f6f64fcec15f389ULL, 0x74efbe618b5b13c8ULL, 0xacdc82b714273e1dULL, 0xdd40bfe003199d17ULL,
	0x37e99257e7e061f8ULL, 0xfa52626904775aaaULL, 0x8bbbf63a463d56f9ULL, 0xf0013f1543a26e64ULL,
	0xa8307e9f879ec898ULL, 0xcc4c27a4150177ccULL, 0x1b432f2cca1d3348ULL, 0xde1d1f8f9f6fa013ULL,
	0x606602a047a7ddd6ULL, 0xd237ab64cc1cb2c7ULL, 0x9b938e7225fcd1d3ULL, 0xec4e03708e0ff476ULL,
	0xfeb2fbda3d03c12dULL, 0xae0bced2ee43889aULL, 0x22cb8923ebfb4f43ULL, 0x69360d013cf7396dULL,
	0x855e3602d2d4e022ULL, 0x073805bad01f784cULL, 0x33e17a133852f546ULL, 0xdf4874058ac7b638ULL,
	0xba92b29c678aa14aULL, 0x0ce89fc76cfaadcdULL, 0x5f9d4e0908339e34ULL, 0xf1afe9291f5923b9ULL,
	0x6e3480f60f4a265fULL, 0xeebf3a2ab29b841cULL, 0xe21938a88f91b4adULL, 0x57dfeff845c6d3c3ULL,
	0x2f006b0bf62caaf2ULL, 0x62f479ef6f75ee78ULL, 0x11a55ad41c8916a9ULL, 0xf229d29084fed453ULL,
	0x42f1c27b16b000e6ULL, 0x2b1f76749823c074ULL, 0x4b76eca3c2745360ULL, 0x8c98f463b91691bdULL,
	0x14bcc93cf1ade66aULL, 0x8885213e6d458397ULL, 0x8e177df0274d4711ULL, 0xb49b73b5503f2951ULL,
	0x10168168c3f96b6bULL, 0x0e3d963b63cab0aeULL, 0x8dfc4b5655a1db14ULL, 0xf789f1356e14de5cULL,
	0x683e68af4e51dac1ULL, 0xc9a84f9d8d4b0fd9ULL, 0x3691e03f52a0f9d1ULL, 0x5ed86e46e1878e80ULL,
	0x3c711a0e99d07150ULL, 0x5a0865b20c4e9310ULL, 0x56fbfc1fe4f0682eULL, 0xea8d5de3105edf9bULL,
	0x71abfdb12379187aULL, 0x2eb99de1bee77b9cULL, 0x21ecc0ea33cf4523ULL, 0x59a4d7521805c7a1ULL,
	0x3896f5eb56ae7c72ULL, 0xaa638f3db18f75dcULL, 0x9f39358dabe9808eULL, 0xb7defa91c00b72acULL,
	0x6b5541fd62492d92ULL, 0x6dc6dee8f92e4d5bULL, 0x353f57abc4beea7eULL, 0x735769d6da5690ceULL,
	0x0a234aa642391484ULL, 0xf6f9508028f80d9dULL, 0xb8e319a27ab3f215ULL, 0x31ad9c1151341a4dULL,
	0x773c22a57bef5805ULL, 0x45c7561a07968633ULL, 0xf913da9e249dbe36ULL, 0xda652d9b78a64c68ULL,
	0x4c27a97f3bc334efULL, 0x76621220e66b17f4ULL, 0x967743899acd7d0bULL, 0xf3ee5bcae0ed6782ULL,
	0x409f753600c879fcULL, 0x06d09a39b5926db6ULL, 0x6f83aeb0317ac588ULL, 0x01e6ca4a86381f21ULL,
	0x66ff3462d19f3025ULL, 0x72207c24ddfd3bfbULL, 0x4af6b6d3e2ece2ebULL, 0x9c994dbec7ea08deULL,
	0x49ace597b09a8bc4ULL, 0xb38c4766cf0797baULL, 0x131b9373c57c2a75ULL, 0xb1822cce61931e58ULL,
	0x9d7555b909ba1c0cULL, 0x127fafdd937d11d2ULL, 0x29da3badc66d92e4ULL, 0xa2c1d57154c2ecbcULL,
	0x58c5134d82f6fe24ULL, 0x1c3ae3515b62274fULL, 0xe907c82e01cb8126ULL, 0xf8ed091913e37fcbULL,
	0x3249d8f9c80046c9ULL, 0x80cf9bede388fb63ULL, 0x1881539a116cf19eULL, 0x5103f3f76bd52457ULL,
	0x15b7e6f5ae47f7a8ULL, 0xdbd7c6ded47e9ccfULL, 0x44e55c410228bb1aULL, 0xb647d4255edb4e99ULL,
	0x5d11882bb8aafc30ULL, 0xf5098bbb29d3212aULL, 0x8fb5ea14e90296b3ULL, 0x677b942157dd025aULL,
	0xfb58e7c0a390acb5ULL, 0x89d3674c83bd4a01ULL, 0x9e2da4df4bf3b93bULL, 0xfcc41e328cab4829ULL,
	0x03f38c96ba582c52ULL, 0xcad1bdbd7fd85db2ULL, 0xbbb442c16082ae83ULL, 0xb95fe86ba5da9ab0ULL,
	0xb22e04673771a93fULL, 0x845358c9493152d8ULL, 0xbe2a488697b4541eULL, 0x95a2dc2dd38e6966ULL,
	0xc02c11ac923c852bULL, 0x2388b1990df2a87bULL, 0x7c8008fa1b4f37beULL, 0x1f70d0c84d54e503ULL,
	0x5490adec7ece57d4ULL, 0x002b3c27d9063a3aULL, 0x7eaea3848030a2bfULL, 0xc602326ded2003c0ULL,
	0x83a7287d69a94086ULL, 0xc57a5fcb30f57a8aULL, 0xb56844e479ebe779ULL, 0xa373b40f05dcbce9ULL,
	0xd71a786e88570ee2ULL, 0x879cbacdbde8f6a0ULL, 0x976ad1bcc164a32fULL, 0xab21e25e9666d78bULL,
	0x901063aae5e5c33cULL, 0x9818b34448698d90ULL, 0xe36487ae3e1e8abbULL, 0xafbdf931893bdcb4ULL,
	0x6345a0dc5fbbd519ULL, 0x8628fe269b9465caULL, 0x1e5d01603f9c51ecULL, 0x4de44006a15049b7ULL,
	0xbf6c70e5f776cbb1ULL, 0x411218f2ef552bedULL, 0xcb0c0708705a36a3ULL, 0xe74d14754f986044ULL,
	0xcd56d9430ea8280eULL, 0xc12591d7535f5065ULL, 0xc83223f1720aef96ULL, 0xc3a0396f7363a51fULL,
};

static sxu64 TigerGet64Le(const unsigned char *z)
{
	return (sxu64)z[0] | ((sxu64)z[1] << 8) | ((sxu64)z[2] << 16) | ((sxu64)z[3] << 24)
	     | ((sxu64)z[4] << 32) | ((sxu64)z[5] << 40) | ((sxu64)z[6] << 48) | ((sxu64)z[7] << 56);
}
#define TIGER_B(X,I) ((unsigned)((X) >> (8*(I))) & 0xff)
/* One round: c takes a word of the schedule, a and b each take four S-box
 * lookups of c's bytes, and b is multiplied by the pass's constant. */
#define TIGER_ROUND(A,B,C,X,MUL) do{ \
		C ^= (X); \
		A -= aTigerT[TIGER_B(C,0)] ^ aTigerT[256+TIGER_B(C,2)] ^ aTigerT[512+TIGER_B(C,4)] ^ aTigerT[768+TIGER_B(C,6)]; \
		B += aTigerT[768+TIGER_B(C,1)] ^ aTigerT[512+TIGER_B(C,3)] ^ aTigerT[256+TIGER_B(C,5)] ^ aTigerT[TIGER_B(C,7)]; \
		B *= (MUL); \
	}while(0)
#define TIGER_PASS(A,B,C,MUL) do{ \
		TIGER_ROUND(A,B,C,x[0],MUL); TIGER_ROUND(B,C,A,x[1],MUL); TIGER_ROUND(C,A,B,x[2],MUL); \
		TIGER_ROUND(A,B,C,x[3],MUL); TIGER_ROUND(B,C,A,x[4],MUL); TIGER_ROUND(C,A,B,x[5],MUL); \
		TIGER_ROUND(A,B,C,x[6],MUL); TIGER_ROUND(B,C,A,x[7],MUL); \
	}while(0)
static void TigerKeySchedule(sxu64 *x)
{
	x[0] -= x[7] ^ 0xA5A5A5A5A5A5A5A5ULL; x[1] ^= x[0]; x[2] += x[1];
	x[3] -= x[2] ^ ((~x[1]) << 19); x[4] ^= x[3]; x[5] += x[4];
	x[6] -= x[5] ^ ((~x[4]) >> 23); x[7] ^= x[6]; x[0] += x[7];
	x[1] -= x[0] ^ ((~x[7]) << 19); x[2] ^= x[1]; x[3] += x[2];
	x[4] -= x[3] ^ ((~x[2]) >> 23); x[5] ^= x[4]; x[6] += x[5];
	x[7] -= x[6] ^ 0x0123456789ABCDEFULL;
}
static void TigerBlock(TigerContext *pCtx,const unsigned char *block)
{
	sxu64 x[8],a,b,c,aa,bb,cc,t;
	int i;
	for( i = 0 ; i < 8 ; i++ ){
		x[i] = TigerGet64Le(&block[8*i]);
	}
	a = aa = pCtx->state[0];
	b = bb = pCtx->state[1];
	c = cc = pCtx->state[2];
	TIGER_PASS(a,b,c,5);
	TigerKeySchedule(x);
	TIGER_PASS(c,a,b,7);
	TigerKeySchedule(x);
	TIGER_PASS(b,c,a,9);
	for( i = 3 ; i < pCtx->nPasses ; i++ ){
		/* each extra pass runs in (a,b,c) order and rotates the registers after */
		TigerKeySchedule(x);
		TIGER_PASS(a,b,c,9);
		t = a; a = c; c = b; b = t;
	}
	pCtx->state[0] = a ^ aa;
	pCtx->state[1] = b - bb;
	pCtx->state[2] = c + cc;
}
PH7_PRIVATE void TigerInit(TigerContext *pCtx,int nPasses,int nOutLen)
{
	SyZero(pCtx,sizeof(*pCtx));
	pCtx->state[0] = 0x0123456789ABCDEFULL;
	pCtx->state[1] = 0xFEDCBA9876543210ULL;
	pCtx->state[2] = 0xF096A5B4C3B2E187ULL;
	pCtx->nPasses = nPasses;
	pCtx->nOutLen = nOutLen;
}
PH7_PRIVATE void TigerUpdate(TigerContext *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 64 - pCtx->nIndex;
		if( n > len ){
			n = len;
		}
		SyMemcpy((const void *)data,(void *)&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n;
		data += n;
		len -= n;
		if( pCtx->nIndex == 64 ){
			TigerBlock(pCtx,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void TigerFinal(TigerContext *pCtx,unsigned char *digest)
{
	unsigned char zOut[24];
	sxu64 nBits = pCtx->nLen << 3;
	int i;
	pCtx->buffer[pCtx->nIndex++] = 0x01;
	if( pCtx->nIndex > 56 ){
		SyZero(&pCtx->buffer[pCtx->nIndex],64 - pCtx->nIndex);
		TigerBlock(pCtx,pCtx->buffer);
		pCtx->nIndex = 0;
	}
	SyZero(&pCtx->buffer[pCtx->nIndex],64 - pCtx->nIndex);
	for( i = 0 ; i < 8 ; i++ ){
		pCtx->buffer[56 + i] = (unsigned char)(nBits >> (8*i));
	}
	TigerBlock(pCtx,pCtx->buffer);
	for( i = 0 ; i < 24 ; i++ ){
		zOut[i] = (unsigned char)(pCtx->state[i / 8] >> (8*(i % 8)));
	}
	SyMemcpy((const void *)zOut,(void *)digest,(sxu32)pCtx->nOutLen);
}
/*
 * HAVAL, from the published specification. Its 136 constant words are the
 * fractional part of pi, taken 32 bits at a time: the first eight seed the
 * registers and each pass after the first adds the next thirty-two, one per
 * step (the table below was generated by computing pi). Pass 1 reads the block
 * in order, the later passes in the specification's own word orders; before
 * each pass's boolean function the seven registers it reads are permuted by
 * the specification's phi for that pass count.
 */
static const sxu32 aHavalPi[136] = {
0x243F6A88U, 0x85A308D3U, 0x13198A2EU, 0x03707344U,
0xA4093822U, 0x299F31D0U, 0x082EFA98U, 0xEC4E6C89U,
0x452821E6U, 0x38D01377U, 0xBE5466CFU, 0x34E90C6CU,
0xC0AC29B7U, 0xC97C50DDU, 0x3F84D5B5U, 0xB5470917U,
0x9216D5D9U, 0x8979FB1BU, 0xD1310BA6U, 0x98DFB5ACU,
0x2FFD72DBU, 0xD01ADFB7U, 0xB8E1AFEDU, 0x6A267E96U,
0xBA7C9045U, 0xF12C7F99U, 0x24A19947U, 0xB3916CF7U,
0x0801F2E2U, 0x858EFC16U, 0x636920D8U, 0x71574E69U,
0xA458FEA3U, 0xF4933D7EU, 0x0D95748FU, 0x728EB658U,
0x718BCD58U, 0x82154AEEU, 0x7B54A41DU, 0xC25A59B5U,
0x9C30D539U, 0x2AF26013U, 0xC5D1B023U, 0x286085F0U,
0xCA417918U, 0xB8DB38EFU, 0x8E79DCB0U, 0x603A180EU,
0x6C9E0E8BU, 0xB01E8A3EU, 0xD71577C1U, 0xBD314B27U,
0x78AF2FDAU, 0x55605C60U, 0xE65525F3U, 0xAA55AB94U,
0x57489862U, 0x63E81440U, 0x55CA396AU, 0x2AAB10B6U,
0xB4CC5C34U, 0x1141E8CEU, 0xA15486AFU, 0x7C72E993U,
0xB3EE1411U, 0x636FBC2AU, 0x2BA9C55DU, 0x741831F6U,
0xCE5C3E16U, 0x9B87931EU, 0xAFD6BA33U, 0x6C24CF5CU,
0x7A325381U, 0x28958677U, 0x3B8F4898U, 0x6B4BB9AFU,
0xC4BFE81BU, 0x66282193U, 0x61D809CCU, 0xFB21A991U,
0x487CAC60U, 0x5DEC8032U, 0xEF845D5DU, 0xE98575B1U,
0xDC262302U, 0xEB651B88U, 0x23893E81U, 0xD396ACC5U,
0x0F6D6FF3U, 0x83F44239U, 0x2E0B4482U, 0xA4842004U,
0x69C8F04AU, 0x9E1F9B5EU, 0x21C66842U, 0xF6E96C9AU,
0x670C9C61U, 0xABD388F0U, 0x6A51A0D2U, 0xD8542F68U,
0x960FA728U, 0xAB5133A3U, 0x6EEF0B6CU, 0x137A3BE4U,
0xBA3BF050U, 0x7EFB2A98U, 0xA1F1651DU, 0x39AF0176U,
0x66CA593EU, 0x82430E88U, 0x8CEE8619U, 0x456F9FB4U,
0x7D84A5C3U, 0x3B8B5EBEU, 0xE06F75D8U, 0x85C12073U,
0x401A449FU, 0x56C16AA6U, 0x4ED3AA62U, 0x363F7706U,
0x1BFEDF72U, 0x429B023DU, 0x37D0D724U, 0xD00A1248U,
0xDB0FEAD3U, 0x49F1C09BU, 0x075372C9U, 0x80991B7BU,
0x25D479D8U, 0xF6E8DEF7U, 0xE3FE501AU, 0xB6794C3BU,
0x976CE0BDU, 0x04C006BAU, 0xC1A94FB6U, 0x409F60C4U
};
static const unsigned char aHavalOrder[4][32] = {
	{  5,14,26,18,11,28, 7,16, 0,23,20,22, 1,10, 4, 8,30, 3,21, 9,17,24,29, 6,19,12,15,13, 2,25,31,27 },
	{ 19, 9, 4,20,28,17, 8,22,29,14,25,12,24,30,16,26,31,15, 7, 3, 1, 0,18,27,13, 6,21,10,23,11, 5, 2 },
	{ 24, 4, 0,14, 2, 7,28,23,26, 6,30,20,18,25,19, 3,22,11,31,21, 8,27,12, 9, 1,29, 5,15,17,10,16,13 },
	{ 27, 3,21,26,17,11,20,29,19, 0,12, 7,13, 8,31,10, 5, 9,14,30,18, 6,28,24, 2,23,16,22, 4, 1,25,15 },
};
/* phi[n-3][pass]: which register (0..6) feeds each of the function's seven
 * inputs x6..x0, for n passes. */
static const unsigned char aHavalPhi[3][5][7] = {
	{ { 1,0,3,5,6,2,4 }, { 4,2,1,0,5,3,6 }, { 6,1,2,3,4,5,0 }, { 0 }, { 0 } },
	{ { 2,6,1,4,5,3,0 }, { 3,5,2,0,1,6,4 }, { 1,4,3,6,0,2,5 }, { 6,4,0,5,2,1,3 }, { 0 } },
	{ { 3,4,1,0,5,2,6 }, { 6,2,1,0,3,4,5 }, { 2,6,0,4,3,1,5 }, { 1,5,3,2,0,4,6 }, { 2,5,0,6,4,3,1 } },
};
static sxu32 HavalF(int iFn,sxu32 x6,sxu32 x5,sxu32 x4,sxu32 x3,sxu32 x2,sxu32 x1,sxu32 x0)
{
	switch( iFn ){
	case 1: return (x1 & x4) ^ (x2 & x5) ^ (x3 & x6) ^ (x0 & x1) ^ x0;
	case 2: return (x1 & x2 & x3) ^ (x2 & x4 & x5) ^ (x1 & x2) ^ (x1 & x4) ^ (x2 & x6)
		^ (x3 & x5) ^ (x4 & x5) ^ (x0 & x2) ^ x0;
	case 3: return (x1 & x2 & x3) ^ (x1 & x4) ^ (x2 & x5) ^ (x3 & x6) ^ (x0 & x3) ^ x0;
	case 4: return (x1 & x2 & x3) ^ (x2 & x4 & x5) ^ (x3 & x4 & x6) ^ (x1 & x4) ^ (x2 & x6)
		^ (x3 & x4) ^ (x3 & x5) ^ (x3 & x6) ^ (x4 & x5) ^ (x4 & x6) ^ (x0 & x4) ^ x0;
	default: return (x1 & x4) ^ (x2 & x5) ^ (x3 & x6) ^ (x0 & x1 & x2 & x3) ^ (x0 & x5) ^ x0;
	}
}
#define HAVAL_ROTR(x,n) (((x) >> (n)) | ((x) << (32 - (n))))
static void HavalBlock(HavalContext *pCtx,const unsigned char *zBlock)
{
	sxu32 W[32],t[8];
	int i,iPass,iStep;
	for( i = 0 ; i < 32 ; ++i ){
		W[i] = (sxu32)zBlock[4*i] | ((sxu32)zBlock[4*i+1] << 8)
			| ((sxu32)zBlock[4*i+2] << 16) | ((sxu32)zBlock[4*i+3] << 24);
	}
	for( i = 0 ; i < 8 ; ++i ){
		t[i] = pCtx->state[i];
	}
	for( iPass = 0 ; iPass < pCtx->nPasses ; ++iPass ){
		const unsigned char *phi = aHavalPhi[pCtx->nPasses - 3][iPass];
		for( iStep = 0 ; iStep < 32 ; ++iStep ){
			/* the registers rotate one place a step: step j writes x7 = t[7-j%8],
			 * reading x6..x0 as the seven below it */
			sxu32 x[7],f,r,w;
			int k,j7 = 7 - (iStep & 7);
			for( k = 0 ; k < 7 ; ++k ){
				x[k] = t[(j7 - 1 - k + 8) & 7];   /* x[0] = x6 ... x[6] = x0 */
			}
			f = HavalF(iPass + 1,x[6 - phi[0]],x[6 - phi[1]],x[6 - phi[2]],x[6 - phi[3]],
				x[6 - phi[4]],x[6 - phi[5]],x[6 - phi[6]]);
			w = iPass == 0 ? W[iStep] : W[aHavalOrder[iPass - 1][iStep]];
			r = HAVAL_ROTR(f,7) + HAVAL_ROTR(t[j7],11) + w;
			if( iPass > 0 ){
				r += aHavalPi[8 + 32 * (iPass - 1) + iStep];
			}
			t[j7] = r;
		}
	}
	for( i = 0 ; i < 8 ; ++i ){
		pCtx->state[i] += t[i];
	}
}
PH7_PRIVATE void HavalInit(HavalContext *pCtx,int nPasses,int nOutBits)
{
	int i;
	SyZero(pCtx,sizeof(*pCtx));
	for( i = 0 ; i < 8 ; ++i ){
		pCtx->state[i] = aHavalPi[i];
	}
	pCtx->nPasses = nPasses;
	pCtx->nOutBits = nOutBits;
}
PH7_PRIVATE void HavalUpdate(HavalContext *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 128 - pCtx->nIndex;
		if( n > len ){
			n = len;
		}
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n;
		data += n;
		len -= n;
		if( pCtx->nIndex == 128 ){
			HavalBlock(pCtx,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void HavalFinal(HavalContext *pCtx,unsigned char *digest)
{
	unsigned char aTail[10];
	sxu64 nBits = pCtx->nLen << 3;
	unsigned char cOne = 0x01,cZero = 0;
	sxu32 *D = pCtx->state,temp;
	int i;
	/* VERSION (1), PASS and FPTLEN in two bytes, then the bit count */
	aTail[0] = (unsigned char)(1 | (pCtx->nPasses << 3) | ((pCtx->nOutBits & 0x3) << 6));
	aTail[1] = (unsigned char)(pCtx->nOutBits >> 2);
	for( i = 0 ; i < 8 ; ++i ){
		aTail[2 + i] = (unsigned char)(nBits >> (8 * i));
	}
	HavalUpdate(pCtx,&cOne,1);
	while( pCtx->nIndex != 118 ){
		HavalUpdate(pCtx,&cZero,1);
	}
	HavalUpdate(pCtx,aTail,10);
	/* fold the eight registers into the output width */
	switch( pCtx->nOutBits ){
	case 128:
		temp = (D[7] & 0x000000FFU) | (D[6] & 0xFF000000U) | (D[5] & 0x00FF0000U) | (D[4] & 0x0000FF00U);
		D[0] += HAVAL_ROTR(temp,8);
		temp = (D[7] & 0x0000FF00U) | (D[6] & 0x000000FFU) | (D[5] & 0xFF000000U) | (D[4] & 0x00FF0000U);
		D[1] += HAVAL_ROTR(temp,16);
		temp = (D[7] & 0x00FF0000U) | (D[6] & 0x0000FF00U) | (D[5] & 0x000000FFU) | (D[4] & 0xFF000000U);
		D[2] += HAVAL_ROTR(temp,24);
		temp = (D[7] & 0xFF000000U) | (D[6] & 0x00FF0000U) | (D[5] & 0x0000FF00U) | (D[4] & 0x000000FFU);
		D[3] += temp;
		break;
	case 160:
		temp = (D[7] & 0x3FU) | (D[6] & (0x7FU << 25)) | (D[5] & (0x3FU << 19));
		D[0] += HAVAL_ROTR(temp,19);
		temp = (D[7] & (0x3FU << 6)) | (D[6] & 0x3FU) | (D[5] & (0x7FU << 25));
		D[1] += HAVAL_ROTR(temp,25);
		temp = (D[7] & (0x7FU << 12)) | (D[6] & (0x3FU << 6)) | (D[5] & 0x3FU);
		D[2] += temp;
		temp = (D[7] & (0x3FU << 19)) | (D[6] & (0x7FU << 12)) | (D[5] & (0x3FU << 6));
		D[3] += temp >> 6;
		temp = (D[7] & (0x7FU << 25)) | (D[6] & (0x3FU << 19)) | (D[5] & (0x7FU << 12));
		D[4] += temp >> 12;
		break;
	case 192:
		temp = (D[7] & 0x1FU) | (D[6] & (0x3FU << 26));
		D[0] += HAVAL_ROTR(temp,26);
		temp = (D[7] & (0x1FU << 5)) | (D[6] & 0x1FU);
		D[1] += temp;
		temp = (D[7] & (0x3FU << 10)) | (D[6] & (0x1FU << 5));
		D[2] += temp >> 5;
		temp = (D[7] & (0x1FU << 16)) | (D[6] & (0x3FU << 10));
		D[3] += temp >> 10;
		temp = (D[7] & (0x1FU << 21)) | (D[6] & (0x1FU << 16));
		D[4] += temp >> 16;
		temp = (D[7] & (0x3FU << 26)) | (D[6] & (0x1FU << 21));
		D[5] += temp >> 21;
		break;
	case 224:
		D[0] += (D[7] >> 27) & 0x1FU;
		D[1] += (D[7] >> 22) & 0x1FU;
		D[2] += (D[7] >> 18) & 0x0FU;
		D[3] += (D[7] >> 13) & 0x1FU;
		D[4] += (D[7] >> 9) & 0x0FU;
		D[5] += (D[7] >> 4) & 0x1FU;
		D[6] += D[7] & 0x0FU;
		break;
	default:
		break;
	}
	for( i = 0 ; i < pCtx->nOutBits / 32 ; ++i ){
		digest[4*i]   = (unsigned char)D[i];
		digest[4*i+1] = (unsigned char)(D[i] >> 8);
		digest[4*i+2] = (unsigned char)(D[i] >> 16);
		digest[4*i+3] = (unsigned char)(D[i] >> 24);
	}
}
#undef HAVAL_ROTR
/*
 * GOST R 34.11-94, from the standard: a 256-bit chaining value, the 256-bit
 * sum of the blocks and the bit length, 32-byte little-endian blocks. Each step
 * derives four keys from the chaining value and the block (the A and P
 * transforms, C3 on the third), encrypts the chaining value's four 64-bit
 * quarters with GOST 28147-89 under them, and mixes with the psi shift. php's
 * "gost" uses the standard's test S-boxes, "gost-crypto" the CryptoPro set
 * (RFC 4357).
 */
static const unsigned char aGostSboxTest[8][16] = {
	{ 4,10, 9, 2,13, 8, 0,14, 6,11, 1,12, 7,15, 5, 3 },
	{14,11, 4,12, 6,13,15,10, 2, 3, 8, 1, 0, 7, 5, 9 },
	{ 5, 8, 1,13,10, 3, 4, 2,14,15,12, 7, 6, 0, 9,11 },
	{ 7,13,10, 1, 0, 8, 9,15,14, 4, 6,12,11, 2, 5, 3 },
	{ 6,12, 7, 1, 5,15,13, 8, 4,10, 9,14, 0, 3,11, 2 },
	{ 4,11,10, 0, 7, 2, 1,13, 3, 6, 8, 5, 9,12,15,14 },
	{13,11, 4, 1, 3,15, 5, 9, 0,10,14, 7, 6, 8, 2,12 },
	{ 1,15,13, 0, 5, 7,10, 4, 9, 2, 3,14, 6,11, 8,12 },
};
static const unsigned char aGostSboxCryptoPro[8][16] = {
	{10, 4, 5, 6, 8, 1, 3, 7,13,12,14, 0, 9, 2,11,15 },
	{ 5,15, 4, 0, 2,13,11, 9, 1, 7, 6, 3,12,14,10, 8 },
	{ 7,15,12,14, 9, 4, 1, 0, 3,11, 5, 2, 6,10, 8,13 },
	{ 4,10, 7,12, 0,15, 2, 8,14, 1, 6, 5,13,11, 9, 3 },
	{ 7, 6, 4,11, 9,12, 2,10, 1, 8, 0,14,15,13, 3, 5 },
	{ 7, 6, 2, 4,13, 9,15, 0,10, 1, 5,11, 8,14,12, 3 },
	{13,14, 4, 1, 7, 0, 5,10, 3,12, 8,15, 6, 2, 9,11 },
	{ 1, 3,10, 9, 5,11, 4,15, 8, 6, 7,14,13, 0, 2,12 },
};
static sxu32 GostG(sxu32 x,sxu32 k,const unsigned char (*sb)[16])
{
	sxu32 t = x + k,r = 0;
	int i;
	for( i = 0 ; i < 8 ; ++i ){
		r |= (sxu32)sb[i][(t >> (4 * i)) & 15] << (4 * i);
	}
	return (r << 11) | (r >> 21);
}
/* GOST 28147-89 on one 64-bit block (two words, low first) under an 8-word key */
static void GostEncrypt(sxu32 *pBlock,const sxu32 *k,const unsigned char (*sb)[16])
{
	sxu32 n1 = pBlock[0],n2 = pBlock[1],t;
	int i;
	for( i = 0 ; i < 32 ; ++i ){
		sxu32 key = i < 24 ? k[i & 7] : k[7 - (i & 7)];
		t = n2 ^ GostG(n1,key,sb);
		n2 = n1;
		n1 = t;
	}
	pBlock[0] = n2;
	pBlock[1] = n1;
}
/* y4||y3||y2||y1 -> (y1^y2)||y4||y3||y2, over eight words (y1 = words 0..1) */
static void GostA(sxu32 *y)
{
	sxu32 a = y[0] ^ y[2],b = y[1] ^ y[3];
	y[0] = y[2]; y[1] = y[3];
	y[2] = y[4]; y[3] = y[5];
	y[4] = y[6]; y[5] = y[7];
	y[6] = a;    y[7] = b;
}
static void GostWordsToBytes(const sxu32 *w,unsigned char *b)
{
	int i;
	for( i = 0 ; i < 8 ; ++i ){
		b[4*i] = (unsigned char)w[i]; b[4*i+1] = (unsigned char)(w[i] >> 8);
		b[4*i+2] = (unsigned char)(w[i] >> 16); b[4*i+3] = (unsigned char)(w[i] >> 24);
	}
}
static void GostBytesToWords(const unsigned char *b,sxu32 *w)
{
	int i;
	for( i = 0 ; i < 8 ; ++i ){
		w[i] = (sxu32)b[4*i] | ((sxu32)b[4*i+1] << 8) | ((sxu32)b[4*i+2] << 16) | ((sxu32)b[4*i+3] << 24);
	}
}
/* P: output byte i + 4k is input byte 8i + k */
static void GostP(const sxu32 *w,sxu32 *pKey)
{
	unsigned char b[32],o[32];
	int i,k;
	GostWordsToBytes(w,b);
	for( i = 0 ; i < 4 ; ++i ){
		for( k = 0 ; k < 8 ; ++k ){
			o[i + 4 * k] = b[8 * i + k];
		}
	}
	GostBytesToWords(o,pKey);
}
/* psi over sixteen 16-bit words, applied n times */
static void GostPsi(unsigned char *b,int n)
{
	while( n-- > 0 ){
		unsigned int e0 = b[0] | (b[1] << 8),e1 = b[2] | (b[3] << 8),e2 = b[4] | (b[5] << 8);
		unsigned int e3 = b[6] | (b[7] << 8),e12 = b[24] | (b[25] << 8),e15 = b[30] | (b[31] << 8);
		unsigned int x = e0 ^ e1 ^ e2 ^ e3 ^ e12 ^ e15;
		int i;
		for( i = 0 ; i < 30 ; ++i ){
			b[i] = b[i + 2];
		}
		b[30] = (unsigned char)x;
		b[31] = (unsigned char)(x >> 8);
	}
}
static void GostStep(GostContext *pCtx,const sxu32 *M)
{
	static const sxu32 aC3[8] = {
		0xff00ff00U, 0xff00ff00U, 0x00ff00ffU, 0x00ff00ffU,
		0x00ffff00U, 0xff0000ffU, 0x000000ffU, 0xff00ffffU
	};
	const unsigned char (*sb)[16] = pCtx->bCryptoPro ? aGostSboxCryptoPro : aGostSboxTest;
	sxu32 U[8],V[8],W[8],K[4][8],S[8];
	unsigned char bS[32],bM[32],bH[32];
	int i,j;
	for( i = 0 ; i < 8 ; ++i ){
		U[i] = pCtx->H[i];
		V[i] = M[i];
		W[i] = U[i] ^ V[i];
	}
	GostP(W,K[0]);
	for( j = 1 ; j < 4 ; ++j ){
		GostA(U);
		if( j == 2 ){
			for( i = 0 ; i < 8 ; ++i ){
				U[i] ^= aC3[i];
			}
		}
		GostA(V);
		GostA(V);
		for( i = 0 ; i < 8 ; ++i ){
			W[i] = U[i] ^ V[i];
		}
		GostP(W,K[j]);
	}
	for( i = 0 ; i < 4 ; ++i ){
		S[2*i] = pCtx->H[2*i];
		S[2*i+1] = pCtx->H[2*i+1];
		GostEncrypt(&S[2*i],K[i],sb);
	}
	/* H' = psi^61(H ^ psi(M ^ psi^12(S))) */
	GostWordsToBytes(S,bS);
	GostPsi(bS,12);
	GostWordsToBytes(M,bM);
	for( i = 0 ; i < 32 ; ++i ){
		bS[i] ^= bM[i];
	}
	GostPsi(bS,1);
	GostWordsToBytes(pCtx->H,bH);
	for( i = 0 ; i < 32 ; ++i ){
		bS[i] ^= bH[i];
	}
	GostPsi(bS,61);
	GostBytesToWords(bS,pCtx->H);
}
/* Sigma += M (mod 2^256) and one step, for a full 32-byte block */
static void GostAbsorb(GostContext *pCtx,const unsigned char *zBlock)
{
	sxu32 M[8];
	sxu64 carry = 0;
	int i;
	GostBytesToWords(zBlock,M);
	for( i = 0 ; i < 8 ; ++i ){
		carry += (sxu64)pCtx->Sigma[i] + M[i];
		pCtx->Sigma[i] = (sxu32)carry;
		carry >>= 32;
	}
	GostStep(pCtx,M);
}
PH7_PRIVATE void GostInit(GostContext *pCtx,int bCryptoPro)
{
	SyZero(pCtx,sizeof(*pCtx));
	pCtx->bCryptoPro = bCryptoPro;
}
PH7_PRIVATE void GostUpdate(GostContext *pCtx,const unsigned char *data,unsigned int len)
{
	pCtx->nLen += len;
	while( len > 0 ){
		unsigned int n = 32 - pCtx->nIndex;
		if( n > len ){
			n = len;
		}
		SyMemcpy(data,&pCtx->buffer[pCtx->nIndex],n);
		pCtx->nIndex += n;
		data += n;
		len -= n;
		if( pCtx->nIndex == 32 ){
			GostAbsorb(pCtx,pCtx->buffer);
			pCtx->nIndex = 0;
		}
	}
}
PH7_PRIVATE void GostFinal(GostContext *pCtx,unsigned char *digest)
{
	sxu32 L[8];
	sxu64 nBits = pCtx->nLen << 3;
	if( pCtx->nIndex > 0 ){
		/* the short last block, zero-filled; the length counts only its bytes */
		SyZero(&pCtx->buffer[pCtx->nIndex],32 - pCtx->nIndex);
		GostAbsorb(pCtx,pCtx->buffer);
		pCtx->nIndex = 0;
	}
	SyZero(L,sizeof(L));
	L[0] = (sxu32)nBits;
	L[1] = (sxu32)(nBits >> 32);
	GostStep(pCtx,L);
	GostStep(pCtx,pCtx->Sigma);
	GostWordsToBytes(pCtx->H,digest);
}
#endif /* PH7_DISABLE_HASH_FUNC */
