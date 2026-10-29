--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unparenthesized nested ternary is a compile-time fatal
--FILE--
<?php
echo "never\n";
$y = $a ? $b : $c ? $d : $e;
?>
--EXPECTF--
%AFatal error:%AUnparenthesized `a ? b : c ? d : e` is not supported. Use either `(a ? b : c) ? d : e` or `a ? b : (c ? d : e)` in %s on line 3
