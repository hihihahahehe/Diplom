#include "crypto.h"
#include "sha/sha256.h"
#ifndef DIPLOM_NO_ASCON
#include "ascon/crypto_aead.h"
#endif
#include <string.h>

void crypto_wipe(void *p, size_t n)
{
    volatile uint8_t *bytes = (volatile uint8_t *)p;
    while (n--) *bytes++ = 0;
}

int crypto_equal(const uint8_t *a, const uint8_t *b, size_t n)
{
    uint8_t diff = 0;
    size_t i;
    for (i = 0; i < n; ++i) diff |= a[i] ^ b[i];
    return diff == 0;
}

void crypto_sha256(const uint8_t *input, size_t n, uint8_t out[32])
{
    SHA256_CTX ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, input, n);
    sha256_final(&ctx, out);
    crypto_wipe(&ctx, sizeof(ctx));
}

/* RFC 2104, with a second slice so HKDF need not buffer arbitrary info. */
static void hmac_parts(const uint8_t *key, size_t kn, const uint8_t *input,
                       size_t n, const uint8_t *suffix, size_t sn, uint8_t out[32])
{
    SHA256_CTX ctx;
    uint8_t pad[64] = {0}, inner[32];
    size_t i;
    if (kn > sizeof(pad)) crypto_sha256(key, kn, pad);
    else if (kn) memcpy(pad, key, kn);
    for (i = 0; i < sizeof(pad); ++i) pad[i] ^= 0x36;
    sha256_init(&ctx);
    sha256_update(&ctx, pad, sizeof(pad));
    sha256_update(&ctx, input, n);
    sha256_update(&ctx, suffix, sn);
    sha256_final(&ctx, inner);
    for (i = 0; i < sizeof(pad); ++i) pad[i] ^= 0x36 ^ 0x5c;
    sha256_init(&ctx);
    sha256_update(&ctx, pad, sizeof(pad));
    sha256_update(&ctx, inner, sizeof(inner));
    sha256_final(&ctx, out);
    crypto_wipe(&ctx, sizeof(ctx));
    crypto_wipe(pad, sizeof(pad));
    crypto_wipe(inner, sizeof(inner));
}

void crypto_hmac(const uint8_t *key, size_t kn, const uint8_t *input, size_t n,
                 uint8_t out[32])
{
    hmac_parts(key, kn, input, n, NULL, 0, out);
}

int crypto_hkdf(const uint8_t *psk, size_t pn, const uint8_t *info, size_t in,
                uint8_t *out, size_t on)
{
    static const uint8_t counter = 1;
    uint8_t prk[32], block[32];
    if (!psk || !pn || (!info && in) || !out || !on || on > sizeof(block)) return 0;
    crypto_hmac(NULL, 0, psk, pn, prk);
    hmac_parts(prk, sizeof(prk), info, in, &counter, 1, block);
    memcpy(out, block, on);
    crypto_wipe(prk, sizeof(prk));
    crypto_wipe(block, sizeof(block));
    return 1;
}

#ifndef DIPLOM_NO_ASCON
static int valid_aead(const uint8_t *key, const uint8_t *nonce, const uint8_t *ad,
                      size_t an, const uint8_t *input, size_t n,
                      const uint8_t *output, const uint8_t *tag)
{
    return key && nonce && tag && (ad || !an) && an <= 68 &&
           n <= 64 && (!n || (input && output));
}

int crypto_seal(const uint8_t key[16], const uint8_t nonce[16], const uint8_t *ad,
                size_t an, const uint8_t *input, size_t n, uint8_t *output, uint8_t tag[16])
{
    static const uint8_t empty = 0;
    uint8_t joined[80];
    unsigned long long length;
    int ok;
    if (!valid_aead(key, nonce, ad, an, input, n, output, tag)) return 0;
    ok = crypto_aead_encrypt(joined, &length, n ? input : &empty, n, ad, an,
                             NULL, nonce, key) == 0 && length == n + 16;
    if (ok) {
        if (n) memcpy(output, joined, n);
        memcpy(tag, joined + n, 16);
    }
    crypto_wipe(joined, sizeof(joined));
    return ok;
}

int crypto_open(const uint8_t key[16], const uint8_t nonce[16], const uint8_t *ad,
                size_t an, const uint8_t *input, size_t n, uint8_t *output,
                const uint8_t tag[16])
{
    uint8_t joined[80], private_plaintext[64];
    unsigned long long length;
    int ok;
    if (!valid_aead(key, nonce, ad, an, input, n, output, tag)) return 0;
    if (n) memcpy(joined, input, n);
    memcpy(joined + n, tag, 16);
    ok = crypto_aead_decrypt(private_plaintext, &length, NULL, joined, n + 16,
                             ad, an, nonce, key) == 0 && length == n;
    if (ok && n) memcpy(output, private_plaintext, n);
    crypto_wipe(private_plaintext, sizeof(private_plaintext));
    crypto_wipe(joined, sizeof(joined));
    return ok;
}
#else
/* Unavailable profiles fail closed even for zero-length input. */
#define UNUSED_AEAD (void)key; (void)nonce; (void)ad; (void)an; \
                    (void)input; (void)n; (void)output; (void)tag
int crypto_open(const uint8_t key[16],const uint8_t nonce[16],const uint8_t *ad,
                size_t an,const uint8_t *input,size_t n,uint8_t *output,const uint8_t tag[16])
{
    UNUSED_AEAD;
    return 0;
}
int crypto_seal(const uint8_t key[16],const uint8_t nonce[16],const uint8_t *ad,
                size_t an,const uint8_t *input,size_t n,uint8_t *output,uint8_t tag[16])
{
    UNUSED_AEAD;
    return 0;
}
#endif
