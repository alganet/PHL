--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
stream_socket_enable_crypto() names its first parameter $stream when it refuses a non-resource or a closed one
--FILE--
<?php
$f = fopen('php://memory', 'r');
fclose($f);
foreach ([false, null, 'x', 1, $f] as $bad) {
    try {
        stream_socket_enable_crypto($bad, true);
    } catch (TypeError $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
}
--EXPECT--
TypeError: stream_socket_enable_crypto(): Argument #1 ($stream) must be of type resource, false given
TypeError: stream_socket_enable_crypto(): Argument #1 ($stream) must be of type resource, null given
TypeError: stream_socket_enable_crypto(): Argument #1 ($stream) must be of type resource, string given
TypeError: stream_socket_enable_crypto(): Argument #1 ($stream) must be of type resource, int given
TypeError: stream_socket_enable_crypto(): Argument #1 ($stream) must be an open stream resource
