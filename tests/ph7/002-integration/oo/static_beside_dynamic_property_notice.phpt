--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A dynamic property beside a static of its name still notices on every instance access
--FILE--
<?php
set_error_handler(function ($no, $msg) { echo "[$no] $msg\n"; return true; });
#[AllowDynamicProperties]
class C {
    public static $x = 'static';
}
function byRef(&$a) { $a[] = 2; }
$c = new C;
$c->x = [1];            // creates a dynamic property beside the static
echo "store done\n";
byRef($c->x);
echo count($c->x), "\n";
$c->x[] = 3;
foreach ($c->x as $v) {}
var_dump(isset($c->x), empty($c->x), $c->x[0] ?? 9);
$r = 'ref';
$c->x =& $r;
var_dump($c->x, C::$x);
$c->x .= '!';
unset($c->x);
echo "unset done\n";
var_dump($c);
?>
--EXPECT--
[8] Accessing static property C::$x as non static
store done
[8] Accessing static property C::$x as non static
[8] Accessing static property C::$x as non static
2
[8] Accessing static property C::$x as non static
[8] Accessing static property C::$x as non static
bool(true)
bool(false)
int(1)
[8] Accessing static property C::$x as non static
[8] Accessing static property C::$x as non static
string(3) "ref"
string(6) "static"
[8] Accessing static property C::$x as non static
[8] Accessing static property C::$x as non static
unset done
object(C)#2 (0) {
}
