--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unset() of a property skips an undefined object variable in silence, as php's UNSET fetch does
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
unset($a->p);
echo "plain\n";
$n = "q";
unset($$n->p);
echo "variable-variable\n";
unset($u->p->q);
echo "deeper\n";
unset($w["k"]);
echo "subscript\n";
function f() { unset($a->p); echo "in a function\n"; }
f();
--EXPECTF--
plain
variable-variable

Warning: Undefined variable $u in %s on line 7
deeper

Warning: Undefined variable $w in %s on line 9
subscript
in a function
