--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unpacking in an attribute argument list is a compile fatal
--FILE--
<?php
#[Attribute]
class N { function __construct(...$a) {} }
#[N(1, ...[2, 3])]
function f() {}
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot use unpacking in attribute argument list %s
