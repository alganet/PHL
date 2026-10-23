--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A Socket's record and an AddressInfo's go with the object, so making and dropping them does not grow memory, and a closed Socket still says so while its object lives
--EXTENSIONS--
sockets
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip AF_UNIX pairs'); ?>
--FILE--
<?php
/* A Socket's record, and an AddressInfo's, go with the object: making and dropping them does not grow memory. */
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 4000; $i++) { $fn(); }
    return memory_get_usage() - $m > 65536 ? 'grows' : 'flat';
}
echo 'create+close: ', flat(function () { $s = socket_create(AF_INET, SOCK_STREAM, SOL_TCP); socket_close($s); }), "\n";
echo 'dropped open: ', flat(function () { $s = socket_create(AF_INET, SOCK_DGRAM, SOL_UDP); }), "\n";
echo 'addrinfo: ', flat(function () { $a = socket_addrinfo_lookup('127.0.0.1', '80', ['ai_family' => AF_INET]); }), "\n";
echo 'pair: ', flat(function () { socket_create_pair(AF_UNIX, SOCK_STREAM, 0, $p); socket_write($p[0], 'x'); socket_read($p[1], 1); }), "\n";
/* a closed socket still says so while its object lives */
$s = socket_create(AF_INET, SOCK_STREAM, SOL_TCP);
socket_close($s);
try { socket_close($s); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
--EXPECT--
create+close: flat
dropped open: flat
addrinfo: flat
pair: flat
Error: socket_close(): Argument #1 ($socket) has already been closed
