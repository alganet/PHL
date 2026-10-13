--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A yield at an eval()'d string's top level is the same compile fatal, and none of the string runs
--FILE--
<?php
echo "before\n";
try {
    eval('echo "inside\n"; yield 1;');
} catch (\Throwable $e) {
    echo get_class($e), "\n";
}
echo "never\n";
?>
--EXPECTF--
before
%AFatal error:%AThe "yield" expression can only be used inside a function in %s : eval()'d code on line 1%A
