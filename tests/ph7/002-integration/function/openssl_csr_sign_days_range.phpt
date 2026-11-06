--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
openssl_csr_sign() refuses a validity out of range
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// openssl_csr_sign() refuses a validity that cannot be counted in seconds
// in a long, or a negative one.
$key = openssl_pkey_new(['private_key_bits' => 1024, 'private_key_type' => OPENSSL_KEYTYPE_RSA]);
$csr = openssl_csr_new(['commonName' => 'example'], $key);
foreach ([-1, PHP_INT_MAX, 365] as $days) {
    $cert = openssl_csr_sign($csr, null, $key, $days);
    echo $days, ': ', $cert === false ? 'false' : get_class($cert), "\n";
}
--EXPECTF--

Warning: openssl_csr_sign(): Days must be between 0 and 106751991167300 in %s on line 7
-1: false

Warning: openssl_csr_sign(): Days must be between 0 and 106751991167300 in %s on line 7
9223372036854775807: false
365: OpenSSLCertificate
