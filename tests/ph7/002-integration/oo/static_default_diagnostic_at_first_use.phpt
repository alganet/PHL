--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A static property default's diagnostic is said at the class's first use, not lost
--DESCRIPTION--
php evaluates a class's static defaults when the class is first used (a
static access, a `new`), with its constants, so a deprecated constant one
reads warns there -- naming the declaration's line -- and once. The default
was evaluated when the class was declared, before error reporting was even
on, and the warning was lost.
--FILE--
<?php
set_error_handler(function ($n, $m, $f, $l) { echo "E[$l]: $m\n"; return true; });
class Dep { #[\Deprecated] const XS = 1; #[\Deprecated] const XK = 3; }
class S4 {
    public static $s = Dep::XS;
    const K = Dep::XK;
}
echo "declared\n";
echo S4::$s, "\n";
echo "read again: ", S4::$s, "\n";
echo S4::K, "\n";
class S5 { public static $t = Dep::XS; }
echo "s5 declared\n";
$o = new S5;
echo "new done\n";
?>
--EXPECT--
declared
E[6]: Constant Dep::XK is deprecated
E[5]: Constant Dep::XS is deprecated
1
read again: 1
3
s5 declared
E[12]: Constant Dep::XS is deprecated
new done