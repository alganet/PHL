--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference function returning a nullsafe chain is a compile fatal
--FILE--
<?php
function &f() { return $a?->b; }
echo "unreached\n";
?>
--EXPECTF--
%s Fatal error:  Cannot take reference of a nullsafe chain %s
