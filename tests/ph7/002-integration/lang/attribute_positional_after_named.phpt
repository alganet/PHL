--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A positional attribute argument after a named one is a compile fatal
--FILE--
<?php
#[Attribute]
class N { function __construct(public $a = 0, public $b = 0) {} }
#[N(a: 1, 2)]
function f() {}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot use positional argument after named argument %s
