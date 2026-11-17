--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
socket_read(), socket_recv() and socket_recvfrom() refuse a length that is not positive or is PHP_INT_MAX
--SKIPIF--
<?php
if (!extension_loaded('sockets')) {
    die("skip this build has no ext/sockets\n");
}
--FILE--
<?php
$listen = socket_create_listen(0);
$udp = socket_create(AF_INET, SOCK_DGRAM, SOL_UDP);
socket_bind($udp, "127.0.0.1");
socket_set_nonblock($udp);
foreach ([PHP_INT_MAX, PHP_INT_MIN, 0, -1] as $n) {
    echo "length $n:\n";
    var_dump(socket_read($listen, $n));
    $data = "kept";
    var_dump(socket_recv($listen, $data, $n, 0), $data);
    $data = "kept";
    $from = "kept";
    var_dump(socket_recvfrom($udp, $data, $n, 0, $from), $data, $from);
}
--EXPECT--
length 9223372036854775807:
bool(false)
bool(false)
string(4) "kept"
bool(false)
string(4) "kept"
string(4) "kept"
length -9223372036854775808:
bool(false)
bool(false)
string(4) "kept"
bool(false)
string(4) "kept"
string(4) "kept"
length 0:
bool(false)
bool(false)
string(4) "kept"
bool(false)
string(4) "kept"
string(4) "kept"
length -1:
bool(false)
bool(false)
string(4) "kept"
bool(false)
string(4) "kept"
string(4) "kept"
