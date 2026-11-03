--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A socket address with a NUL byte is refused before it is resolved
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
foreach (["tcp://localhost\0.example.com:1", "udp://localhost\0x:1", "localhost\0.x:80"] as $a) {
  var_dump(@stream_socket_client($a, $en, $es, 0.5)); echo $en, ' ', $es, "\n";
}
var_dump(@fsockopen("localhost\0.example.com", 1, $en, $es, 0.5)); echo $en, ' ', $es, "\n";
var_dump(@stream_socket_server("tcp://127.0.0.1\0x:0", $en, $es)); echo $en, ' ', $es, "\n";
$s = @stream_socket_client("tcp://localhost\0.example.com:1", $en, $es, 0.5); echo error_get_last()['message'] ?? '', "\n";

--EXPECTF--
bool(false)
0 The hostname must not contain null bytes
bool(false)
0 The hostname must not contain null bytes
bool(false)
0 The hostname must not contain null bytes
bool(false)
0 The hostname must not contain null bytes
bool(false)
0 The hostname must not contain null bytes
stream_socket_client(): Unable to connect to tcp://localhost\0.example.com:1 (The hostname must not contain null bytes)
