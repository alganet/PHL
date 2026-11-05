--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XXH3 secret keeps up to 256 bytes
--INI--
error_reporting=-1
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
// php keeps up to 256 bytes of an XXH3 secret and warns about the rest.
function secret(int $n): string {
    $s = '';
    for ($i = 0; $i < $n; $i++) {
        $s .= chr(($i * 53 + 7) & 0xff);
    }
    return $s;
}
$data = str_repeat("0123456789abcdef", 80);
foreach (['xxh3', 'xxh128'] as $algo) {
    foreach ([192, 193, 224, 255, 256] as $n) {
        $ctx = hash_init($algo, options: ['secret' => secret($n)]);
        foreach (str_split($data, 333) as $chunk) {
            hash_update($ctx, $chunk);
        }
        $streamed = hash_final($ctx);
        echo "$algo $n ", hash($algo, $data, options: ['secret' => secret($n)]), " ",
            var_export($streamed === hash($algo, $data, options: ['secret' => secret($n)]), true), "\n";
    }
    // Past 256 the tail is discarded: the digest is the 256-byte one.
    echo "$algo 300 ", var_export(
        hash($algo, $data, options: ['secret' => secret(300)])
            === hash($algo, $data, options: ['secret' => secret(256)]), true), "\n";
}
--EXPECTF--
xxh3 192 364c8f3f15a8d67e true
xxh3 193 c38ee8a8508b91de true
xxh3 224 c87c4faf03bffedb true
xxh3 255 fac0adf05b610484 true
xxh3 256 090c9c5589da15b2 true
xxh3 300 
Warning: hash(): xxh3: Secret content exceeding 256 bytes discarded in %s on line 23
true
xxh128 192 61ecaa74ab9d91c7364c8f3f15a8d67e true
xxh128 193 307b09bc6458d00bc38ee8a8508b91de true
xxh128 224 78d588d235686115c87c4faf03bffedb true
xxh128 255 8adea9b6258a7a8bfac0adf05b610484 true
xxh128 256 0c00f677af39fe4b090c9c5589da15b2 true
xxh128 300 
Warning: hash(): xxh128: Secret content exceeding 256 bytes discarded in %s on line 23
true
