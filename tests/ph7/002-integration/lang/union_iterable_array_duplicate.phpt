--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
iterable beside array is a duplicate type
--DESCRIPTION--
php reads `iterable` as Traversable|array, so `array` beside it -- before or
after -- is "Duplicate type array is redundant", and so is a second `iterable`.
--FILE--
<?php
function f(array|int|iterable $x) {}
echo "unreached\n";
?>
--EXPECTF--
%ADuplicate type array is redundant in %s on line 2%A
