--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
touch() answers an empty name with a bare false, before it looks at the times
--FILE--
<?php
// php returns false for an empty name right after reading its arguments: no
// "Unable to create file" warning, and not even the null-mtime ValueError.
set_error_handler(function ($no, $msg) {
    if (!(error_reporting() & $no)) return true;
    echo "W: $msg\n";
    return true;
});
foreach ([fn() => touch(''), fn() => touch('', 5), fn() => touch('', null, 5), fn() => touch('', 5, 6)] as $i => $f) {
    echo $i, ' ';
    try { echo var_export($f(), true), "\n"; } catch (Throwable $t) { echo get_class($t), ': ', $t->getMessage(), "\n"; }
}
--EXPECT--
0 false
1 false
2 false
3 false
