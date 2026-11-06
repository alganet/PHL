--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The arguments php reads as paths refuse a NUL byte
--FILE--
<?php
// php reads these arguments as paths (Z_PARAM_PATH): a NUL byte in one is
// refused before the function does anything, so a name cannot be cut short.
$calls = [
    'getprotobyname' => fn() => getprotobyname("tcp\0udp"),
    'getservbyname #1' => fn() => getservbyname("http\0", 'tcp'),
    'getservbyname #2' => fn() => getservbyname('http', "tcp\0"),
    'getservbyport' => fn() => getservbyport(80, "tcp\0"),
    'ip2long' => fn() => ip2long("10.0.0.1\0junk"),
    'gzopen' => fn() => gzopen("archive.gz\0.txt", 'r'),
    'gzfile' => fn() => gzfile("archive.gz\0"),
    'readgzfile' => fn() => readgzfile("archive.gz\0"),
    'session_name' => fn() => session_name("SID\0X"),
    'session_create_id' => fn() => session_create_id("pre\0"),
    'timezone_open' => fn() => timezone_open("UTC\0Europe/Paris"),
    'openssl_cms_encrypt' => fn() => openssl_cms_encrypt("in\0put", 'out', [], []),
    'openssl_pkcs7_decrypt' => fn() => openssl_pkcs7_decrypt('in', "out\0", 'cert'),
];
foreach ($calls as $label => $f) {
    try {
        var_dump($f());
    } catch (ValueError $e) {
        echo $label, ": ", $e->getMessage(), "\n";
    }
}
// without the byte they run as before
var_dump(getprotobyname('tcp'), ip2long('10.0.0.1'), timezone_open('UTC')->getName());
--EXPECT--
getprotobyname: getprotobyname(): Argument #1 ($protocol) must not contain any null bytes
getservbyname #1: getservbyname(): Argument #1 ($service) must not contain any null bytes
getservbyname #2: getservbyname(): Argument #2 ($protocol) must not contain any null bytes
getservbyport: getservbyport(): Argument #2 ($protocol) must not contain any null bytes
ip2long: ip2long(): Argument #1 ($ip) must not contain any null bytes
gzopen: gzopen(): Argument #1 ($filename) must not contain any null bytes
gzfile: gzfile(): Argument #1 ($filename) must not contain any null bytes
readgzfile: readgzfile(): Argument #1 ($filename) must not contain any null bytes
session_name: session_name(): Argument #1 ($name) must not contain any null bytes
session_create_id: session_create_id(): Argument #1 ($prefix) must not contain any null bytes
timezone_open: timezone_open(): Argument #1 ($timezone) must not contain any null bytes
openssl_cms_encrypt: openssl_cms_encrypt(): Argument #1 ($input_filename) must not contain any null bytes
openssl_pkcs7_decrypt: openssl_pkcs7_decrypt(): Argument #2 ($output_filename) must not contain any null bytes
int(6)
int(167772161)
string(3) "UTC"
