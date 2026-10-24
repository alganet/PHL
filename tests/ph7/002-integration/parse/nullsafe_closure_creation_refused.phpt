--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A first-class callable at the end of a nullsafe chain is php's compile refusal
--FILE--
<?php
$o = null;
$g = $o?->a->m(...);
echo "unreachable\n";
?>
--EXPECTF--
%AFatal error:%ACannot combine nullsafe operator with Closure creation in %s on line 3%A
