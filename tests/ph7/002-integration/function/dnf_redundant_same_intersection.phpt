--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two intersections naming the same classes in any order and case are the same type, refused
--FILE--
<?php
echo "never\n";
interface A {} interface B {}
class K { function __construct(public (B&A)|(a&b) $p) {} }
?>
--EXPECTF--
%AFatal error:%AType a&b is redundant with type B&A in %s on line 4
%A
