#ifndef DIPLOM_CRYPTO_H
#define DIPLOM_CRYPTO_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Buffers must span the declared sizes. Zero-length input may be NULL.
 * SHA and HMAC outputs are always 32 bytes. Truncate only at the data layer. */
void crypto_sha256(const uint8_t *input, size_t n, uint8_t out[32]);
void crypto_hmac(const uint8_t *key, size_t kn, const uint8_t *input, size_t n,
                 uint8_t out[32]);
/* HKDF-Extract uses an omitted salt. HKDF-Expand supports one block (1..32). */
int crypto_hkdf(const uint8_t *psk, size_t pn, const uint8_t *info, size_t in,
                uint8_t *out, size_t on);
int crypto_equal(const uint8_t *a, const uint8_t *b, size_t n);
void crypto_wipe(void *p, size_t n);
/* AEAD supports <=64 payload bytes and <=68 AD bytes. Overlap of payload
 * input and output is allowed. A failed open leaves the output untouched. */
int crypto_seal(const uint8_t key[16], const uint8_t nonce[16],
                const uint8_t *ad, size_t an, const uint8_t *input, size_t n,
                uint8_t *output, uint8_t tag[16]);
int crypto_open(const uint8_t key[16], const uint8_t nonce[16],
                const uint8_t *ad, size_t an, const uint8_t *input, size_t n,
                uint8_t *output, const uint8_t tag[16]);
int crypto_selftest(void);
#ifdef __cplusplus
}
#endif
#endif
