--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mixed in a union is refused the moment php reaches it
--DESCRIPTION--
php refuses `mixed` beside any other type -- even `null`, even itself -- with
"Type mixed can only be used as a standalone type". It checks members left to
right, so the refusal comes before anything a LATER member would be refused
for (here `self` outside a class), and after a duplicate among earlier ones.
--FILE--
<?php
echo "unreached\n";
function f(mixed|self $x) {}
?>
--EXPECTF--
%AType mixed can only be used as a standalone type in %s on line 3%A
