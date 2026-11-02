--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ReflectionAttribute's string form writes a closure argument as php's Closure(name)
--FILE--
<?php
namespace N;

#[\Attr(static function ($foo) {
    echo $foo;
}, 5)]
function foo() { }

$r = new \ReflectionFunction('N\foo');
foreach ($r->getAttributes() as $attribute) {
    echo $attribute;
}
?>
--EXPECT--
Attribute [ Attr ] {
  - Arguments [2] {
    Argument #0 [ Closure({closure:N\foo():4}) ]
    Argument #1 [ 5 ]
  }
}
