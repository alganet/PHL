--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A closure return type after its use clause may name self, parent or static anywhere
--FILE--
<?php
$b = 1;
$f = function () use ($b): self { return $this; };
$g = function () use ($b): ?static { return null; };
var_dump($g());
function h() { $b = 2; return function () use ($b): ?parent { return null; }; }
var_dump((h())());
class C {
    function m() { $b = 3; return function () use ($b): static { return $this; }; }
}
$o = new C;
var_dump(($o->m())() === $o);
echo "ok\n";
?>
--EXPECT--
NULL
NULL
bool(true)
ok
