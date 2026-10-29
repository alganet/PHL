--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A short ternary nested unparenthesized in a ternary's else is a compile-time fatal
--FILE--
<?php
echo "never\n";
$y = $a ? $b : $c ?: $d;
?>
--EXPECTF--
%AFatal error:%AUnparenthesized `a ? b : c ?: d` is not supported. Use either `(a ? b : c) ?: d` or `a ? b : (c ?: d)` in %s on line 3
