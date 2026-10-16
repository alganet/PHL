--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return of a string offset is the reference Error
--DESCRIPTION--
php fetches the operand of a `return` in a function declared `&` for writing,
and a string offset cannot be either end of a reference: the return raises
"Cannot create references to/from string offsets", catchable around the return
inside the function as well as by the caller. This engine handed out the
one-character string.
--FILE--
<?php
/* A function declared `&` fetches `$s[1]` for writing, and a string OFFSET is no
 * slot: php raises the Error every other reference to one raises, at the return,
 * whether the caller binds the answer or not. A try around that return catches
 * it in the function, and its catch may return in turn; a finally runs first. */
function &offset() { $s = 'abc'; return $s[1]; }
function &negative() { static $s = 'abc'; return $s[-1]; }
function &nested() { $a = ['abc']; return $a[0][1]; }
function &caught() {
    $s = 'abc';
    try { return $s[1]; }
    catch (Error $e) { echo "  inside: ", $e->getMessage(), "\n"; return $s; }
}
function &with_finally() { $s = 'abc'; try { return $s[1]; } finally { echo "  finally\n"; } }
class Holder { public $s = 'abc'; function &char() { return $this->s[0]; } }
function by_value() { $s = 'abc'; return $s[1]; }
foreach (['offset', 'negative', 'nested', 'caught', 'with_finally'] as $fn) {
    echo "$fn:\n";
    try { $r = &$fn(); echo "  bound: "; var_dump($r); }
    catch (Error $e) { echo "  ", get_class($e), ": ", $e->getMessage(), "\n"; }
}
echo "method:\n";
try { $h = new Holder; $r = &$h->char(); var_dump($r); }
catch (Error $e) { echo "  ", $e->getMessage(), "\n"; }
echo "taken by value:\n";
try { $v = offset(); var_dump($v); }
catch (Error $e) { echo "  ", $e->getMessage(), "\n"; }
echo "a function not declared &:\n";
var_dump(by_value());
?>
--EXPECT--
offset:
  Error: Cannot create references to/from string offsets
negative:
  Error: Cannot create references to/from string offsets
nested:
  Error: Cannot create references to/from string offsets
caught:
  inside: Cannot create references to/from string offsets
  bound: string(3) "abc"
with_finally:
  finally
  Error: Cannot create references to/from string offsets
method:
  Cannot create references to/from string offsets
taken by value:
  Cannot create references to/from string offsets
a function not declared &:
string(1) "b"
