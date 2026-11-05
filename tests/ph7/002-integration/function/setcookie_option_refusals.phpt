--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
setcookie() refuses a bad path, domain, expiry or partitioned option
--FILE--
<?php
// php_setcookie()'s refusals for the options: a path or domain carrying one
// of the bytes that would break the header, an expiry past the year 9999,
// and "partitioned" without "secure" -- each a ValueError naming its caller.
$calls = [
    'path argument' => fn() => setcookie('id', '1', 0, '/a b'),
    'domain argument' => fn() => setcookie('id', '1', 0, '/', "example.org\r\n"),
    'path option' => fn() => setcookie('id', '1', ['path' => '/a;b']),
    'domain option' => fn() => setcookie('id', '1', ['domain' => "a\x0bb"]),
    'raw path' => fn() => setrawcookie('id', '1', ['path' => '/a,b']),
    'expires 10000' => fn() => setcookie('id', '1', 253402300800),
    'expires option' => fn() => setcookie('id', '1', ['expires' => PHP_INT_MAX]),
    'partitioned alone' => fn() => setcookie('id', '1', ['partitioned' => true]),
    'path before domain' => fn() => setcookie('id', '1', ['domain' => 'x y', 'path' => 'p q']),
];
foreach ($calls as $label => $f) {
    try {
        var_dump($f());
    } catch (ValueError $e) {
        echo $label, ": ", $e->getMessage(), "\n";
    }
}
--EXPECT--
path argument: setcookie(): "path" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
domain argument: setcookie(): "domain" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
path option: setcookie(): "path" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
domain option: setcookie(): "domain" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
raw path: setrawcookie(): "path" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
expires 10000: setcookie(): "expires" option cannot have a year greater than 9999
expires option: setcookie(): "expires" option cannot have a year greater than 9999
partitioned alone: setcookie(): "partitioned" option cannot be used without "secure" option
path before domain: setcookie(): "path" option cannot contain ",", ";", " ", "\t", "\r", "\n", "\013", or "\014"
