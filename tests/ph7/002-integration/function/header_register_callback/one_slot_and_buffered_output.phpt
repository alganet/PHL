--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
header_register_callback() keeps one callback and waits for a buffered flush
--FILE--
<?php
// One slot: a second registration replaces the first. Buffered output sends
// nothing until the buffer is flushed, and what the callback writes then goes
// out ahead of the buffered bytes.
header_register_callback(function () { echo "[first]"; });
header_register_callback(function () { echo "[second]"; });
ob_start();
echo "buffered";
var_dump(headers_sent());
ob_end_flush();
echo "\nafter\n";
--EXPECT--
[second]bufferedbool(false)

after
