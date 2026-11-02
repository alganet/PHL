--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An operand below an undefined variable keeps its bytes through the warning's error handler
--FILE--
<?php
// the warning for an undefined index variable runs the error handler, which
// rewrites the string an operand below is still reading from
set_error_handler(function () { $GLOBALS['s'] = 8; return true; });
$s = str_repeat('a', 64);
var_dump($s[$undefined]);
var_dump($s);
// (what php answers here hangs on whether the string outlived the handler,
// so only that the read finishes is checked)
$s = str_repeat('b', 64);
$r = $s[$alsoUndefined] ?? 'default';
var_dump($s);
echo "done\n";
--EXPECT--
NULL
int(8)
int(8)
done
