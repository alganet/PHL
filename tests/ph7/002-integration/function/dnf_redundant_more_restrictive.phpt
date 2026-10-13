--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An intersection naming a class a union already holds is refused as more restrictive than it, iterable counting as Traversable
--FILE--
<?php
namespace N;
echo "never\n";
interface A {}
function ok((A&\Iterator)|\Traversable $x) {}
function f((A&\Traversable)|iterable $x) {}
?>
--EXPECTF--
%AFatal error:%AType N\A&Traversable is redundant as it is more restrictive than type Traversable in %s on line 6
%A
