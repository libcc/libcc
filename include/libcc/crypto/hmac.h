#ifndef _C_CC_HMAC_H_INCLUDED_
#define _C_CC_HMAC_H_INCLUDED_

#include "md5.h"
#include "sha.h"

/* Set up for C function definitions, even when using C++ */
#ifdef __cplusplus
extern "C" {
#endif

#define _CC_SHA1_              1
#define _CC_SHA224_            2
#define _CC_SHA256_            3
#define _CC_SHA384_            4
#define _CC_SHA512_            5
#define _CC_MD5_               6

typedef struct _cc_hmac {
    uintptr_t handle;
    byte_t *key;
    size_t key_length;
    size_t block_length;
    void (*reset)(struct _cc_hmac *);
#ifndef _CC_USE_OPENSSL_
    void (*update)(struct _cc_hmac *, const byte_t *, size_t);
    void (*final)(struct _cc_hmac *, byte_t *, int32_t *);
#else
    uintptr_t mac;
#endif
    byte_t method;
} _cc_hmac_t;

/**/
_CC_API_PUBLIC(void) _cc_hmac_init(_cc_hmac_t *ctx, byte_t method, const byte_t *key, size_t key_length);
_CC_API_PUBLIC(void) _cc_hmac_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length);
_CC_API_PUBLIC(void) _cc_hmac_update(_cc_hmac_t *ctx, const byte_t *input, size_t length);
_CC_API_PUBLIC(void) _cc_free_hmac(_cc_hmac_t *ctx);
/**/
_CC_API_PUBLIC(int) _cc_hmac(byte_t type, const byte_t *input, size_t input_length, const byte_t *key, size_t key_length, tchar_t *output);

/* Ends C function definitions when using C++ */
#ifdef __cplusplus
}
#endif

#endif /*_C_CC_HMAC_H_INCLUDED_*/
