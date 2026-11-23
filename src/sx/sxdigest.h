/**
 * SPDX-FileCopyrightText: 2011, 2012, 2013, 2014 Symisc Systems <licensing@symisc.net>
 * SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
 * SPDX-License-Identifier: BSD-3-Clause
 */
#ifndef __SXDIGEST_H__
#define __SXDIGEST_H__

#include "sxtypes.h"

#ifndef PH7_DISABLE_HASH_FUNC
/* MD5 context */
typedef struct MD5Context MD5Context;
struct MD5Context {
	sxu32 buf[4];
	sxu32 bits[2];
	unsigned char in[64];
};

/* SHA1 context */
typedef struct SHA1Context SHA1Context;
struct SHA1Context {
	unsigned int state[5];
	unsigned int count[2];
	unsigned char buffer[64];
};

/* SHA-224 / SHA-256 context. The variants differ in the initial hash value
 * (chosen by Init) and the output length: Final emits exactly nDigestLen bytes
 * (28 or 32), which also lets HMAC key-reduction rely on the zero-padding past
 * the digest. */
typedef struct SHA256Context SHA256Context;
struct SHA256Context {
	sxu32 state[8];
	sxu64 nLen;              /* total bytes hashed */
	unsigned char buffer[64];
	sxu32 nIndex;            /* bytes currently buffered (0..63) */
	int nDigestLen;          /* 32 (sha256) or 28 (sha224) — set by Init */
};

/* SHA-384 / SHA-512 context (same factoring; Final emits nDigestLen = 64 or 48). */
typedef struct SHA512Context SHA512Context;
struct SHA512Context {
	sxu64 state[8];
	sxu64 nLen;              /* total bytes hashed (high 64 bits unused for realistic input) */
	unsigned char buffer[128];
	sxu32 nIndex;            /* bytes currently buffered (0..127) */
	int nDigestLen;          /* 64 (sha512) or 48 (sha384) — set by Init */
};

/* MD4 context (MD5's predecessor; same 64-byte block and little-endian output,
 * three rounds instead of four). */
typedef struct MD4Context MD4Context;
struct MD4Context {
	sxu32 state[4];
	sxu64 nLen;
	unsigned char buffer[64];
	sxu32 nIndex;
};

/* MD2 context. Its block is 16 bytes, its state is a 48-byte permutation
 * buffer, and its CHECKSUM is chained across blocks through nL -- which is why
 * a streaming implementation has to keep it. */
typedef struct MD2Context MD2Context;
struct MD2Context {
	unsigned char X[48];
	unsigned char C[16];
	unsigned char buffer[16];
	sxu32 nIndex;
	unsigned char nL;
};

/* SHA-3 (Keccak-f[1600]) context. The four digest lengths differ only in the
 * RATE they absorb at: 200 - 2*digest bytes, i.e. 144/136/104/72. */
typedef struct KeccakContext KeccakContext;
struct KeccakContext {
	sxu64 A[25];             /* the 1600-bit state, as little-endian lanes */
	sxu32 nRate;             /* bytes absorbed per permutation */
	sxu32 nIndex;            /* bytes absorbed into the current block */
	int nDigestLen;
};

/* RIPEMD-128/160/256/320 context. All four run two parallel lines over the
 * same 64-byte block; the 256/320 pair keeps both lines' state as the digest
 * instead of combining them, so ten words cover every variant. */
#define RMD_128 0
#define RMD_160 1
#define RMD_256 2
#define RMD_320 3
/*
 * Whirlpool (Barreto & Rijmen; ISO/IEC 10118-3): a 512-bit state, 64-byte blocks,
 * Miyaguchi-Preneel over the dedicated W cipher, and a 256-bit length field --
 * whose high half no message here can reach, so the count is kept in bytes.
 */
typedef struct WhirlpoolContext WhirlpoolContext;
struct WhirlpoolContext {
	sxu64 hash[8];
	sxu64 nLen;              /* bytes absorbed */
	unsigned char buffer[64];
	sxu32 nIndex;            /* bytes staged in buffer */
};
/*
 * Tiger (Anderson & Biham): three 64-bit registers, 64-byte blocks, the original
 * 0x01 padding, a little-endian length; php registers 3- and 4-pass variants and
 * truncates the 24-byte digest to 16 or 20.
 */
typedef struct TigerContext TigerContext;
struct TigerContext {
	sxu64 state[3];
	sxu64 nLen;              /* bytes absorbed */
	unsigned char buffer[64];
	sxu32 nIndex;            /* bytes staged in buffer */
	int nPasses;             /* 3 or 4 */
	int nOutLen;             /* 16, 20 or 24 */
};
/*
 * HAVAL (Zheng, Pieprzyk & Seberry, 1992): eight 32-bit registers, 128-byte
 * blocks of 32 little-endian words, 3, 4 or 5 passes, a 128..256-bit output
 * folded from the eight; php registers all fifteen.
 */
typedef struct HavalContext HavalContext;
struct HavalContext {
	sxu32 state[8];
	sxu64 nLen;              /* bytes absorbed */
	unsigned char buffer[128];
	sxu32 nIndex;            /* bytes staged in buffer */
	int nPasses;             /* 3, 4 or 5 */
	int nOutBits;            /* 128, 160, 192, 224 or 256 */
};
/*
 * GOST R 34.11-94: the 256-bit chaining value, the block sum and the length;
 * 32-byte blocks. bCryptoPro picks RFC 4357's S-boxes (php's gost-crypto).
 */
typedef struct GostContext GostContext;
struct GostContext {
	sxu32 H[8];
	sxu32 Sigma[8];
	sxu64 nLen;              /* bytes absorbed */
	unsigned char buffer[32];
	sxu32 nIndex;            /* bytes staged in buffer */
	int bCryptoPro;
};
typedef struct RipemdContext RipemdContext;
struct RipemdContext {
	sxu32 state[10];
	sxu64 nLen;
	unsigned char buffer[64];
	sxu32 nIndex;
	int nKind;
};

/*
 * The checksum/short-hash family (crc32, crc32b, crc32c, adler32, the four FNV
 * variants and joaat). Every one of them is a single accumulator fed one byte
 * at a time, so they share a context and one Update: the KIND chosen by Init
 * says which recurrence to run and how many bytes Final emits. They are not
 * cryptographic hashes and php refuses them wherever a key is involved.
 *
 * A kind added here must be named in ALL THREE of SumInit/SumUpdate/SumFinal:
 * they are three switches over the same set, and a kind that reaches only two
 * of them is an accumulator no Final knows the width of.
 */
#define SUM_CRC32    0   /* CRC-32/BZIP2: MSB-first, digest emitted REVERSED */
#define SUM_CRC32B   1   /* the ordinary reflected CRC-32 crc32() answers */
#define SUM_CRC32C   2   /* Castagnoli */
#define SUM_ADLER32  3
#define SUM_FNV132   4
#define SUM_FNV1A32  5
#define SUM_FNV164   6
#define SUM_FNV1A64  7
#define SUM_JOAAT    8
typedef struct SumContext SumContext;
struct SumContext {
	int nKind;      /* one of SUM_* */
	sxu64 nS0;      /* the accumulator (crc / hash / adler's low half) */
	sxu64 nS1;      /* adler32's high half; unused elsewhere */
	sxu32 nPend;    /* bytes hashed since the last adler32 reduction */
};

/*
 * The seeded fast-hash family: MurmurHash3 in its three shapes and xxHash in
 * two. Unlike the checksums these consume fixed-size BLOCKS, so the context
 * carries the partial block a chunked feed leaves behind; and unlike every
 * other algorithm here they take a SEED, which is what hash()'s $options
 * argument carries. The seed is 32-bit for murmur3a/murmur3c/xxh32 and 64-bit
 * for murmur3f/xxh64 -- php truncates rather than rejecting the difference.
 */
#define MUR_3A  0   /* MurmurHash3 x86_32  -> 4 bytes  */
#define MUR_3C  1   /* MurmurHash3 x86_128 -> 16 bytes */
#define MUR_3F  2   /* MurmurHash3 x64_128 -> 16 bytes */
typedef struct MurmurContext MurmurContext;
struct MurmurContext {
	int nKind;               /* one of MUR_* */
	sxu32 h32[4];            /* the x86 lanes (murmur3a uses h32[0] alone) */
	sxu64 h64[2];            /* the x64 lanes */
	sxu64 nLen;              /* total bytes fed */
	unsigned char zBlock[16];/* the partial block */
	sxu32 nBlock;            /* bytes in zBlock */
};
#define XXH_32  0
#define XXH_64  1
typedef struct XxhContext XxhContext;
struct XxhContext {
	int nKind;               /* XXH_32 or XXH_64 */
	sxu64 v[4];              /* the four accumulators (32-bit ones in the low half) */
	sxu64 nSeed;
	sxu64 nLen;
	unsigned char zBlock[32];
	sxu32 nBlock;
};

/*
 * XXH3, in its 64- and 128-bit widths. It is a different algorithm from xxh64
 * rather than a wider one, and its state is the largest here by an order of
 * magnitude: eight accumulators, a 256-byte staging buffer, and a SECRET of
 * up to 256 bytes that is either the algorithm's own constant, one derived from a seed,
 * or one the caller supplied. php exposes all three (hash()'s $options carries
 * `seed` or `secret`, never both) and REFUSES to serialize a context in this
 * state, which is why it is the one family whose HashContext cannot round-trip
 * through serialize().
 */
#define XXH3_SECRET_SIZE      192  /* the default secret, and the derived one */
#define XXH3_SECRET_MIN       136  /* the shortest secret php accepts */
#define XXH3_SECRET_MAX       256  /* the longest it keeps (php's own buffer) */
#define XXH3_STRIPE_LEN        64
#define XXH3_ACC_NB             8
#define XXH3_BUFFER_SIZE      256
#define XXH3_MIDSIZE_MAX      240  /* above this the accumulator loop runs */
typedef struct Xxh3Context Xxh3Context;
struct Xxh3Context {
	int b128;                             /* 0 = xxh3 (8 bytes), 1 = xxh128 (16) */
	sxu64 acc[XXH3_ACC_NB];               /* the eight accumulators */
	sxu64 nTotal;                         /* bytes fed so far */
	sxu64 nSeed;                          /* the seed, 0 when none */
	int bUseSeed;                         /* a seed was given (digest re-runs the short path with it) */
	sxu32 nSecret;                        /* secret bytes in use (192, or the caller's length up to 256) */
	sxu32 nStripesSoFar;                  /* position inside the current secret block */
	sxu32 nStripesPerBlock;
	sxu32 nSecretLimit;
	sxu32 nBuffered;                      /* bytes staged in zBuf */
	unsigned char zSecret[XXH3_SECRET_MAX];
	unsigned char zBuf[XXH3_BUFFER_SIZE];
};

/* A union over every digest context so a single fixed-size, correctly-aligned
 * buffer can back any algorithm (used by the hash() descriptor dispatch). */
typedef union HashCtx {
	MD5Context md5;
	SHA1Context sha1;
	SHA256Context sha256;
	SHA512Context sha512;
	SumContext sum;
	MurmurContext murmur;
	XxhContext xxh;
	Xxh3Context xxh3;
	MD4Context md4;
	MD2Context md2;
	KeccakContext keccak;
	RipemdContext ripemd;
	WhirlpoolContext whirlpool;
	TigerContext tiger;
	HavalContext haval;
	GostContext gost;
} HashCtx;

/* Digest function prototypes */
PH7_PRIVATE sxi32 MD5Init(MD5Context *pCtx);
PH7_PRIVATE void MD5Update(MD5Context *ctx, const unsigned char *buf, unsigned int len);
PH7_PRIVATE void MD5Final(unsigned char digest[16], MD5Context *ctx);
PH7_PRIVATE sxi32 SyMD5Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[16]);

PH7_PRIVATE void SHA1Init(SHA1Context *context);
PH7_PRIVATE void SHA1Update(SHA1Context *context,const unsigned char *data,unsigned int len);
PH7_PRIVATE void SHA1Final(SHA1Context *context, unsigned char digest[20]);
PH7_PRIVATE sxi32 SySha1Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[20]);

PH7_PRIVATE void SHA256Init(SHA256Context *pCtx);   /* SHA-256 (32-byte digest) */
PH7_PRIVATE void SHA224Init(SHA256Context *pCtx);   /* SHA-224 (28-byte digest) */
PH7_PRIVATE void SHA256Update(SHA256Context *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void SHA256Final(SHA256Context *pCtx,unsigned char *digest);
PH7_PRIVATE sxi32 SySha256Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[32]);

PH7_PRIVATE void SHA512Init(SHA512Context *pCtx);   /* SHA-512 (64-byte digest) */
PH7_PRIVATE void SHA384Init(SHA512Context *pCtx);   /* SHA-384 (48-byte digest) */
PH7_PRIVATE void SHA512Update(SHA512Context *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void SHA512Final(SHA512Context *pCtx,unsigned char *digest);
PH7_PRIVATE sxi32 SySha512Compute(const void *pIn,sxu32 nLen,unsigned char zDigest[64]);

PH7_PRIVATE sxu32 SyCrc32(const void *pSrc,sxu32 nLen);

PH7_PRIVATE void SHA512_224Init(SHA512Context *pCtx); /* SHA-512/224 (28-byte digest) */
PH7_PRIVATE void SHA512_256Init(SHA512Context *pCtx); /* SHA-512/256 (32-byte digest) */

PH7_PRIVATE void MD4Init(MD4Context *pCtx);
PH7_PRIVATE void MD4Update(MD4Context *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void MD4Final(MD4Context *pCtx,unsigned char *digest);

PH7_PRIVATE void MD2Init(MD2Context *pCtx);
PH7_PRIVATE void MD2Update(MD2Context *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void MD2Final(MD2Context *pCtx,unsigned char *digest);

PH7_PRIVATE void KeccakInit(KeccakContext *pCtx,int nDigestLen);
PH7_PRIVATE void KeccakUpdate(KeccakContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void KeccakFinal(KeccakContext *pCtx,unsigned char *digest);

PH7_PRIVATE void RipemdInit(RipemdContext *pCtx,int nKind);
PH7_PRIVATE void RipemdUpdate(RipemdContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void RipemdFinal(RipemdContext *pCtx,unsigned char *digest);
PH7_PRIVATE void WhirlpoolInit(WhirlpoolContext *pCtx);
PH7_PRIVATE void WhirlpoolUpdate(WhirlpoolContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void WhirlpoolFinal(WhirlpoolContext *pCtx,unsigned char *digest);
PH7_PRIVATE void TigerInit(TigerContext *pCtx,int nPasses,int nOutLen);
PH7_PRIVATE void TigerUpdate(TigerContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void TigerFinal(TigerContext *pCtx,unsigned char *digest);
PH7_PRIVATE void HavalInit(HavalContext *pCtx,int nPasses,int nOutBits);
PH7_PRIVATE void HavalUpdate(HavalContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void HavalFinal(HavalContext *pCtx,unsigned char *digest);
PH7_PRIVATE void GostInit(GostContext *pCtx,int bCryptoPro);
PH7_PRIVATE void GostUpdate(GostContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void GostFinal(GostContext *pCtx,unsigned char *digest);

PH7_PRIVATE void SumInit(SumContext *pCtx,int nKind);
PH7_PRIVATE void SumUpdate(SumContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void SumFinal(SumContext *pCtx,unsigned char *digest);
PH7_PRIVATE void MurmurInit(MurmurContext *pCtx,int nKind,sxu64 nSeed);
PH7_PRIVATE void MurmurUpdate(MurmurContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void MurmurFinal(MurmurContext *pCtx,unsigned char *digest);

PH7_PRIVATE void XxhInit(XxhContext *pCtx,int nKind,sxu64 nSeed);
PH7_PRIVATE void XxhUpdate(XxhContext *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void XxhFinal(XxhContext *pCtx,unsigned char *digest);
PH7_PRIVATE void Xxh3Init(Xxh3Context *pCtx,int b128,sxu64 nSeed,
	const unsigned char *zSecret,sxu32 nSecret);
PH7_PRIVATE void Xxh3Update(Xxh3Context *pCtx,const unsigned char *data,unsigned int len);
PH7_PRIVATE void Xxh3Final(Xxh3Context *pCtx,unsigned char *digest);
#endif /* PH7_DISABLE_HASH_FUNC */

/* SyBinToHexConsumer is a general helper (used by bin2hex, md5_file, etc.)
 * Declare it regardless of PH7_DISABLE_HASH_FUNC so callers that remain
 * available in reduced builds still see the prototype.
 */
PH7_PRIVATE sxi32 SyBinToHexConsumer(const void *pIn,sxu32 nLen,ProcConsumer xConsumer,void *pConsumerData);

#endif /* __SXDIGEST_H__ */
