#include <libcc/alloc.h>
#include <libcc/string.h>
#include <libcc/crypto/hmac.h>

#define MAX_BLOCKLEN 128

#ifdef _CC_USE_OPENSSL_
#include <openssl/hmac.h>
#include <openssl/evp.h>
#else
_CC_API_PRIVATE(void) _hmac_init_block(_cc_hmac_t *ctx, byte_t *block, byte_t cp) {
    int i;
    for (i = 0; i < ctx->key_length; i++) {
        block[i] = *(ctx->key + i) ^ cp;
    }
    for (i = (int)ctx->key_length; i < (int)ctx->block_length; i++) {
        block[i] = cp;
    }
}
#endif /* _CC_USE_OPENSSL_ */

_CC_API_PRIVATE(void) __hmac_md5_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "MD5", 0}, {NULL, 0, NULL, 0}};
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_md5_init((_cc_md5_t *)ctx->handle);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

#ifndef _CC_USE_OPENSSL_
_CC_API_PRIVATE(void) __hmac_md5_update(_cc_hmac_t *ctx, const byte_t *input, size_t length) {
    _cc_md5_update((_cc_md5_t*)ctx->handle, input, length);
}

_CC_API_PRIVATE(void) __hmac_md5_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length) {
    _cc_md5_final((_cc_md5_t*)ctx->handle, digest);
    if (length) {
        *length = _CC_MD5_DIGEST_LENGTH_;
    }
}
#endif /* _CC_USE_OPENSSL_ */
/*
 * SHA-1 context setup
 */
_CC_API_PRIVATE(void) __hmac_sha1_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "SHA1", 0}, {NULL, 0, NULL, 0}};
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_sha1_init((_cc_sha1_t *)ctx->handle);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

#ifndef _CC_USE_OPENSSL_
/*
 * SHA-1 process buffer
 */
_CC_API_PRIVATE(void) __hmac_sha1_update(_cc_hmac_t *ctx, const byte_t *input, size_t length) {
    _cc_sha1_update((_cc_sha1_t *)ctx->handle, input, length);
}

/*
 * SHA-1 final digest
 */
_CC_API_PRIVATE(void) __hmac_sha1_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length) {
    _cc_sha1_final((_cc_sha1_t *)ctx->handle, digest, length);
}

#endif /* _CC_USE_OPENSSL_ */

_CC_API_PRIVATE(void) __hmac_sha256_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "SHA256", 0}, {NULL, 0, NULL, 0}};
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_sha256_init((_cc_sha256_t *)ctx->handle, false);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

_CC_API_PRIVATE(void) __hmac_sha224_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "SHA224", 0}, {NULL, 0, NULL, 0}};
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_sha256_init((_cc_sha256_t *)ctx->handle, true);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

#ifndef _CC_USE_OPENSSL_
/*
 * SHA-256 process buffer
 */
_CC_API_PRIVATE(void) __hmac_sha256_update(_cc_hmac_t *ctx, const byte_t *input, size_t length) {
    _cc_sha256_update((_cc_sha256_t *)ctx->handle, input, length);
}

/*
 * SHA-256 final digest
 */
_CC_API_PRIVATE(void) __hmac_sha256_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length) {
    _cc_sha256_final((_cc_sha256_t *)ctx->handle, digest, length);
}
#endif /* _CC_USE_OPENSSL_ */

_CC_API_PRIVATE(void) __hmac_sha384_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "SHA384", 0}, {NULL, 0, NULL, 0}}; 
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_sha512_init((_cc_sha512_t *)ctx->handle, true);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

_CC_API_PRIVATE(void) __hmac_sha512_init(_cc_hmac_t *ctx) {
#ifdef _CC_USE_OPENSSL_
    OSSL_PARAM params[] = {{"digest", OSSL_PARAM_UTF8_STRING, "SHA512", 0}, {NULL, 0, NULL, 0}}; 
    EVP_MAC_init((EVP_MAC_CTX *)ctx->handle, ctx->key, ctx->key_length, params);
#else
    byte_t block[MAX_BLOCKLEN];
    _hmac_init_block(ctx, block, 0x36);
    _cc_sha512_init((_cc_sha512_t *)ctx->handle, false);
    ctx->update(ctx, block, ctx->block_length);
#endif
}

#ifndef _CC_USE_OPENSSL_
/*
 * SHA-512 process buffer
 */
_CC_API_PRIVATE(void) __hmac_sha512_update(_cc_hmac_t *ctx, const byte_t *input, size_t length) {
    _cc_sha512_update((_cc_sha512_t *)ctx->handle, input, length);
}
/*
 * SHA-512 final digest
 */
_CC_API_PRIVATE(void) __hmac_sha512_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length) {
    _cc_sha512_final((_cc_sha512_t *)ctx->handle, digest, length);
}
#endif /* _CC_USE_OPENSSL_ */

_CC_API_PUBLIC(void) _cc_hmac_update(_cc_hmac_t *ctx, const byte_t *input, size_t length) {
#ifndef _CC_USE_OPENSSL_
    ctx->update(ctx, input, length);
#else
    EVP_MAC_update((EVP_MAC_CTX *)ctx->handle, input, length);
#endif
}

_CC_API_PUBLIC(void) _cc_hmac_final(_cc_hmac_t *ctx, byte_t *digest, int32_t *length) {
#ifndef _CC_USE_OPENSSL_
    byte_t block[MAX_BLOCKLEN];

    ctx->final(ctx, digest, length);
    ctx->reset(ctx);

    _hmac_init_block(ctx, block, 0x5C);

    ctx->update(ctx, block, ctx->block_length);
    ctx->update(ctx, digest, *length);
    ctx->final(ctx, digest, length);
#else
    if (digest && length) {
        size_t ref = *length;
        EVP_MAC_final((EVP_MAC_CTX *)ctx->handle, digest, &ref, ref);
        *length = (int32_t)ref;
    }
#endif
}

_CC_API_PUBLIC(void) _cc_free_hmac(_cc_hmac_t *ctx) {
#ifndef _CC_USE_OPENSSL_
    _cc_free((void*)ctx->handle);
#else
    EVP_MAC_CTX_free((EVP_MAC_CTX *)ctx->handle);
    EVP_MAC_free((EVP_MAC *)ctx->mac);
#endif
    _cc_free(ctx->key);
}

_CC_API_PUBLIC(void) _cc_hmac_init(_cc_hmac_t *ctx, byte_t method, const byte_t *key, size_t key_length) {
#ifndef _CC_USE_OPENSSL_
    byte_t digest[MAX_BLOCKLEN];
    int32_t digest_length = MAX_BLOCKLEN;
#endif
    if (key == NULL || key_length == 0) {
        return ;
    }
#ifdef _CC_USE_OPENSSL_
    ctx->mac = (uintptr_t)EVP_MAC_fetch(NULL, "HMAC", NULL);
    ctx->handle = (uintptr_t)EVP_MAC_CTX_new((EVP_MAC *)ctx->mac);
#endif
    ctx->method = method;

    switch (method) {
        case _CC_SHA1_:
            ctx->block_length = 64;
            ctx->reset = __hmac_sha1_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_sha1_update;
            ctx->final = __hmac_sha1_final;
#endif
            break;
        case _CC_SHA256_:
            ctx->block_length = 64;
            ctx->reset = __hmac_sha256_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_sha256_update;
            ctx->final = __hmac_sha256_final;
#endif
            break;
        case _CC_SHA224_:
            ctx->block_length = 64;
            ctx->reset = __hmac_sha224_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_sha256_update;
            ctx->final = __hmac_sha256_final;
#endif
            break;
        case _CC_SHA384_:
            ctx->block_length = 128;
            ctx->reset = __hmac_sha384_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_sha512_update;
            ctx->final = __hmac_sha512_final;
#endif
            break;
        case _CC_SHA512_:
            ctx->block_length = 128;
            ctx->reset = __hmac_sha512_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_sha512_update;
            ctx->final = __hmac_sha512_final;
#endif
            break;
        case _CC_MD5_:
            ctx->block_length = 64;
            ctx->reset = __hmac_md5_init;
#ifndef _CC_USE_OPENSSL_
            ctx->update = __hmac_md5_update;
            ctx->final = __hmac_md5_final;
#endif
            break;
    }

#ifndef _CC_USE_OPENSSL_
    if (key_length > ctx->block_length) {
        ctx->update(ctx, key, key_length);
        ctx->final(ctx, digest, &digest_length);
        key_length = digest_length;
        key = digest;
    }
#endif

    ctx->key = (byte_t*)_cc_malloc(key_length);
    memcpy(ctx->key, key, key_length);
    ctx->key_length = key_length;
    ctx->reset(ctx);
}

/*
 *
 */
_CC_API_PUBLIC(int) _cc_hmac(byte_t type, const byte_t *input, size_t length, const byte_t *key, size_t key_length, tchar_t *output) {
    byte_t digest[MAX_BLOCKLEN];
    _cc_hmac_t hmac;
    int32_t digest_length = MAX_BLOCKLEN;

    _cc_hmac_init(&hmac, type, key, key_length);
    _cc_hmac_update(&hmac, input, length);
    _cc_hmac_final(&hmac, digest, &digest_length);
    _cc_free_hmac(&hmac);

    return (int)_cc_bytes2hex(digest, digest_length, output, digest_length * 2);
}
