#include "../crypto.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
/* RFC 4231 #5 uses the same left truncation as the data profile. */
static void hmac_truncation_test(void)
{
    static const uint8_t expected[16] = {
        0xa3,0xb6,0x16,0x74,0x73,0x10,0x0e,0xe0,
        0x6e,0x0c,0x79,0x6c,0x29,0x55,0x55,0x2b
    };
    static const uint8_t message[] = "Test With Truncation";
    uint8_t key[20], result[32];
    memset(key, 0x0c, sizeof(key));
    crypto_hmac(key, sizeof(key), message, sizeof(message)-1, result);
    assert(crypto_equal(expected,result,16));
}
int main(void)
{
    uint8_t key[16]={0}, nonce[16]={0}, ad[68]={0}, pt[64], ct[64], out[64], tag[16];
    size_t i,n;
    assert(crypto_selftest());
    hmac_truncation_test();
    for (i=0;i<64;i++) pt[i]=(uint8_t)(i+0x40);
    for (n=0;n<=64;n++) {
        nonce[0]=(uint8_t)n;
        assert(crypto_seal(key,nonce,ad,sizeof(ad),pt,n,ct,tag));
        assert(crypto_open(key,nonce,ad,sizeof(ad),ct,n,out,tag));
        assert(memcmp(out,pt,n)==0);
        memset(out,0xa5,sizeof(out));
        tag[n%16]^=1;
        assert(!crypto_open(key,nonce,ad,sizeof(ad),ct,n,out,tag));
        tag[n%16]^=1;
        ad[n%68]^=1;
        assert(!crypto_open(key,nonce,ad,sizeof(ad),ct,n,out,tag));
        ad[n%68]^=1;
        nonce[15]^=1;
        assert(!crypto_open(key,nonce,ad,sizeof(ad),ct,n,out,tag));
        nonce[15]^=1;
        if(n) {
            ct[n-1]^=1;
            assert(!crypto_open(key,nonce,ad,sizeof(ad),ct,n,out,tag));
        }
        for(i=0;i<sizeof(out);i++) assert(out[i]==0xa5);
    }
    assert(!crypto_seal(key,nonce,ad,69,pt,4,ct,tag));
    assert(!crypto_seal(key,nonce,ad,0,pt,65,ct,tag));
    assert(!crypto_open(key,nonce,ad,0,pt,65,ct,tag));
    assert(!crypto_hkdf(key,16,ad,0,out,33));
    puts("PASS SHA-256, HMAC, HKDF, Ascon KATs, all payload sizes and failed open");
    return 0;
}
