--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
openssl_seal() and openssl_open() refuse a missing IV for a cipher that uses one
--FILE--
<?php
// A cipher that uses an IV needs one: openssl_seal() must be given the &$iv
// it writes the generated one back through, and openssl_open() one of the
// right length.
$key = openssl_pkey_new(['private_key_bits' => 1024, 'private_key_type' => OPENSSL_KEYTYPE_RSA]);
$pub = openssl_pkey_get_details($key)['key'];
function attempt(string $label, callable $f): void {
    try {
        var_dump($f());
    } catch (ValueError $e) {
        echo "$label: ", $e->getMessage(), "\n";
    }
}
attempt('seal, CBC, no &$iv', fn() => openssl_seal('msg', $out, $ek, [$pub], 'AES-128-CBC'));
attempt('seal, ECB, no &$iv', fn() => is_int(openssl_seal('msg', $out, $ek, [$pub], 'AES-128-ECB')));
openssl_seal('the message', $sealed, $keys, [$pub], 'AES-128-CBC', $iv);
var_dump(strlen($iv));
attempt('open, no iv', fn() => openssl_open($sealed, $plain, $keys[0], $key, 'AES-128-CBC'));
attempt('open, null iv', fn() => openssl_open($sealed, $plain, $keys[0], $key, 'AES-128-CBC', null));
attempt('open, short iv', fn() => @openssl_open($sealed, $plain, $keys[0], $key, 'AES-128-CBC', 'short'));
openssl_open($sealed, $plain, $keys[0], $key, 'AES-128-CBC', $iv);
var_dump($plain);
--EXPECT--
seal, CBC, no &$iv: openssl_seal(): Argument #6 ($iv) cannot be null for the chosen cipher algorithm
bool(true)
int(16)
open, no iv: openssl_open(): Argument #6 ($iv) cannot be null for the chosen cipher algorithm
open, null iv: openssl_open(): Argument #6 ($iv) cannot be null for the chosen cipher algorithm
bool(false)
string(11) "the message"
