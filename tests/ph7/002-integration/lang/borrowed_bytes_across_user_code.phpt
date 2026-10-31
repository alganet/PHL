--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A value borrowing a variable's bytes survives user code rewriting it
--FILE--
<?php
class Magic {
    public function __isset($x) { $GLOBALS['name'] = 24; return true; }
    public function __get($x) { var_dump($x); return 42; }
}
$obj = new Magic;
$name = str_repeat('foo', 2);
var_dump($obj->$name ?? 12);
var_dump($name);

class Rewrites implements ArrayAccess {
    public function offsetExists($x): bool { $GLOBALS['key'] = 24; return true; }
    public function offsetGet($x): mixed { var_dump($x); return 42; }
    public function offsetSet($x, $y): void {}
    public function offsetUnset($x): void {}
}
$key = str_repeat('bar', 2);
$o = new Rewrites;
var_dump($o[$key] ?? 12);

$c = str_repeat("abcd", 10);
ob_start(function () use (&$c) { $c = 0; return ''; }, 1);
class Echoes { function __toString() { echo "a"; return "abc"; } }
$x = $c . new Echoes;
ob_end_clean();
echo $x, "\n";

class Rewriter { function __toString() { global $my_var; $my_var = 0; return ","; } }
$my_var = str_repeat("A,", 8);
var_dump(count(call_user_func_array("explode", array(new Rewriter(), &$my_var))));
?>
--EXPECT--
string(6) "foofoo"
int(42)
int(24)
string(6) "barbar"
int(42)
abcdabcdabcdabcdabcdabcdabcdabcdabcdabcdabc
int(9)
