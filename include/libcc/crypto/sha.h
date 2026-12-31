#ifndef _C_CC_SHA_H_INCLUDED_
#define _C_CC_SHA_H_INCLUDED_

#include "../cores.h"

#define _CC_SHA1_DIGEST_LENGTH_       20
#define _CC_SHA224_DIGEST_LENGTH_     28
#define _CC_SHA256_DIGEST_LENGTH_     32
#define _CC_SHA384_DIGEST_LENGTH_     48
#define _CC_SHA512_DIGEST_LENGTH_     64

#define _CC_KECCAK1600_WIDTH_         1600

/* Set up for C function definitions, even when using C++ */
#ifdef __cplusplus
extern "C" {
#endif

extern const byte_t sha_padding[128];

typedef struct _cc_sha1 {
#ifndef _CC_USE_OPENSSL_
    uint32_t total[2]; /*!< number of bytes processed  */
    uint32_t state[5]; /*!< intermediate digest state  */
    byte_t buffer[64]; /*!< data block being processed */
#else
    uintptr_t handle;
#endif
} _cc_sha1_t;

/*
 * SHA-1 context setup
 */
_CC_API_PUBLIC(void) _cc_sha1_init(_cc_sha1_t *ctx);
/*
 * SHA-1 process buffer
 */
_CC_API_PUBLIC(void) _cc_sha1_update(_cc_sha1_t *ctx, const byte_t *input, size_t length);
/*
 * SHA-1 final digest
 */
_CC_API_PUBLIC(void) _cc_sha1_final(_cc_sha1_t *ctx, byte_t *digest, int32_t *length);

typedef struct _cc_sha256 {
#ifndef _CC_USE_OPENSSL_
    uint32_t total[2]; /*!< number of bytes processed  */
    uint32_t state[8]; /*!< intermediate digest state  */
    byte_t buffer[64]; /*!< data block being processed */
    byte_t is224;
#else
    uintptr_t handle;
#endif
} _cc_sha256_t;

/*
 * SHA-256/244 context setup
 */
_CC_API_PUBLIC(void) _cc_sha256_init(_cc_sha256_t *ctx, bool_t is224);
/*
 * SHA-256 process buffer
 */
_CC_API_PUBLIC(void) _cc_sha256_update(_cc_sha256_t *ctx, const byte_t *input, size_t length);
/*
 * SHA-256 final digest
 */
_CC_API_PUBLIC(void) _cc_sha256_final(_cc_sha256_t *ctx, byte_t *digest, int32_t *length);

/**
 * @brief          SHA-256 context structure
 */
typedef struct _cc_sha512 {
#ifndef _CC_USE_OPENSSL_
    uint64_t total[2];  /*!< number of bytes processed  */
    uint64_t state[8];  /*!< intermediate digest state  */
    byte_t buffer[128]; /*!< data block being processed */
    byte_t is384;
#else
    uintptr_t handle;
#endif
} _cc_sha512_t;

/*
 * SHA-512 context setup
 */
_CC_API_PUBLIC(void) _cc_sha512_init(_cc_sha512_t *ctx, bool_t is384);
/*
 * SHA-512 process buffer
 */
_CC_API_PUBLIC(void) _cc_sha512_update(_cc_sha512_t *ctx, const byte_t *input, size_t length);
/*
 * SHA-512 final digest
 */
_CC_API_PUBLIC(void) _cc_sha512_final(_cc_sha512_t *ctx, byte_t *digest, int32_t *digest_length);


/**/
_CC_API_PUBLIC(void) _cc_sha1(const byte_t* input, size_t length, tchar_t* output);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha1_fp(FILE* fp, tchar_t* output);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha1_from_file(const tchar_t* file, tchar_t* output);
/**/
_CC_API_PUBLIC(void) _cc_sha256(const byte_t* input, size_t length, tchar_t* output, bool_t is224);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha256_fp(FILE *fp, tchar_t *output, bool_t is224);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha256_from_file(const tchar_t* file, tchar_t* output, bool_t is224);
/**/
_CC_API_PUBLIC(void) _cc_sha512(const byte_t* input, size_t length, tchar_t* output, bool_t is384);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha512_fp(FILE *fp, tchar_t *output, bool_t is384);
/**/
_CC_API_PUBLIC(bool_t) _cc_sha512_from_file(const tchar_t* file, tchar_t* output, bool_t is384);

/* Ends C function definitions when using C++ */
#ifdef __cplusplus
}
#endif

#endif /*_C_CC_SHA_H_INCLUDED_*/
