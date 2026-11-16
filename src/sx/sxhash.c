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
#endif /* PH7_DISABLE_HASH_FUNC */
