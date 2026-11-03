--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Socket timeouts that are infinite, NaN or out of range are refused
--FILE--
<?php
foreach ([INF, -INF, NAN, -2.0, -1.5, 1e19, 18446744073710.0] as $v) {
    try { @fsockopen("127.0.0.1", 1, $e, $s, $v); echo "connected\n"; } catch (ValueError $x) { echo $x->getMessage(), "\n"; }
}
foreach ([-1.0, 0.0] as $v) {
    $r = @fsockopen("127.0.0.1", 1, $e, $s, $v);
    echo var_export($v, true), ' ', $r === false ? 'refused' : 'connected', "\n";
}
try { pfsockopen("127.0.0.1", 1, $e, $s, NAN); } catch (ValueError $x) { echo $x->getMessage(), "\n"; }
$server = stream_socket_server("tcp://127.0.0.1:0", $errno, $errstr);
foreach ([NAN, INF, -INF] as $v) {
    try { stream_socket_accept($server, $v); } catch (ValueError $x) { echo $x->getMessage(), "\n"; }
    try { stream_socket_client("tcp://127.0.0.1:1", timeout: $v); } catch (ValueError $x) { echo $x->getMessage(), "\n"; }
}
fclose($server);
--EXPECT--
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
fsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
-1.0 refused
0.0 refused
pfsockopen(): Argument #5 ($timeout) must be -1 or between 0 and 18446744073709
stream_socket_accept(): Argument #2 ($timeout) must be a finite value
stream_socket_client(): Argument #4 ($timeout) must be a finite value
stream_socket_accept(): Argument #2 ($timeout) must be a finite value
stream_socket_client(): Argument #4 ($timeout) must be a finite value
stream_socket_accept(): Argument #2 ($timeout) must be a finite value
stream_socket_client(): Argument #4 ($timeout) must be a finite value
