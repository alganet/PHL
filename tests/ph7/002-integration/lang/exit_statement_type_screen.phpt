--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An exit statement's operand meets exit()'s `string|int $status` type, as php 8.4's call does
--FILE--
<?php
foreach (['[]', 'new stdClass', '#[A] function () {}', '#[A] fn() => 1'] as $src) {
    try {
        eval("exit($src);");
    } catch (TypeError $e) {
        echo $e->getMessage(), "\n";
    }
}
echo "still running\n";
exit("done\n");
?>
--EXPECT--
exit(): Argument #1 ($status) must be of type string|int, array given
exit(): Argument #1 ($status) must be of type string|int, stdClass given
exit(): Argument #1 ($status) must be of type string|int, Closure given
exit(): Argument #1 ($status) must be of type string|int, Closure given
still running
done
