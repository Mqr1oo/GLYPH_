// glyph_license_core.h - checks a GLYPH activation. Pure: no Arduino, so the
// native tests (test/test_main.cpp) run exactly this code.
//
// An activation is an ECDSA P-256 signature, made by the activation server
// (worker/index.js), over the text "GLYPH-LIC-1:" + the chip ID in 12
// capital hex digits. It is 64 bytes, r then s. Only the server holds the
// private key; the public half is built into the firmware (glyph_license.ino).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "mbedtls/md.h"
#include "mbedtls/ecp.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/bignum.h"

#define GLYPH_LICENSE_PREFIX "GLYPH-LIC-1:"
static const size_t GLYPH_LICENSE_SIG_LEN = 64;

// 12 capital hex digits, nothing else.
inline bool glyphChipIdValid(const char *chip) {
    if (!chip || strlen(chip) != 12) return false;
    for (int i = 0; i < 12; i++) {
        char c = chip[i];
        if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

// True when sig is the server's signature for this chip. pub is the public
// key as 65 bytes: 04, X, Y.
inline bool glyphLicenseVerify(const char *chip, const uint8_t *sig, size_t sigLen,
                               const uint8_t pub[65]) {
    if (!glyphChipIdValid(chip) || !sig || sigLen != GLYPH_LICENSE_SIG_LEN) return false;

    char msg[32];
    const size_t pre = strlen(GLYPH_LICENSE_PREFIX);
    memcpy(msg, GLYPH_LICENSE_PREFIX, pre);
    memcpy(msg + pre, chip, 12);

    uint8_t hash[32];
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (!md || mbedtls_md(md, (const unsigned char *)msg, pre + 12, hash) != 0) return false;

    mbedtls_ecp_group grp;
    mbedtls_ecp_point q;
    mbedtls_mpi r, s;
    mbedtls_ecp_group_init(&grp);
    mbedtls_ecp_point_init(&q);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);
    bool ok = mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_SECP256R1) == 0
           && mbedtls_ecp_point_read_binary(&grp, &q, pub, 65) == 0
           && mbedtls_ecp_check_pubkey(&grp, &q) == 0
           && mbedtls_mpi_read_binary(&r, sig, 32) == 0
           && mbedtls_mpi_read_binary(&s, sig + 32, 32) == 0
           && mbedtls_ecdsa_verify(&grp, hash, sizeof(hash), &q, &r, &s) == 0;
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);
    mbedtls_ecp_point_free(&q);
    mbedtls_ecp_group_free(&grp);
    return ok;
}
