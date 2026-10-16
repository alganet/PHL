--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return of something that is no variable notices, and binds the value
--DESCRIPTION--
php asks at compile time whether the operand of a `return` in a function
declared `&` is a variable, an element, a property or a call. Anything else --
a ternary, `?:`, `??`, `&&`, arithmetic, an assignment, a cast, `new` -- raises
"Only variable references should be returned by reference" when it returns, and
a caller binding by reference gets the value. This engine judged by whether the
answer still carried a variable's stack slot, which a branch or an operand left
on it: those returns said nothing, and `$r = &f()` bound the caller to the
variable the taken branch named.
--FILE--
<?php
/* Whether a by-reference return hands out a variable is php's COMPILE-time
 * question about the operand: a variable, an element, a property or a call is
 * one; a ternary, `??`, `?:`, `&&`, arithmetic, an assignment, a cast, `new` or
 * a literal is not, and returning it is the notice -- and the caller who binds
 * gets the value, never the variable a branch happened to name. */
set_error_handler(function ($no, $msg, $file, $line) {
    echo "  notice: $msg (line $line)\n";
    return true;
});
function &ternary($c) { static $x = 1, $y = 2; return $c ? $x : $y; }
function &short_ternary() { static $s = 1; return $s ?: 0; }
function &coalesce() { static $a = [1]; return $a[0] ?? 2; }
function &logical_and() { $a = 1; $b = 2; return $a && $b; }
function &sum() { $u = 1; return $u + 1; }
function &assignment() { $x = 1; return $x = 5; }
function &cast() { $x = 1; return (int) $x; }
function &negation() { $a = 1; return -$a; }
function &interpolation() { $a = 'x'; return "$a"; }
function &increment() { $x = 1; return $x++; }
function &instance() { return new stdClass; }
function &parenthesized() { static $p = 1; return ($p); }
function &element() { static $e = [1]; return $e[0]; }
function &property() { static $o; $o ??= new stdClass; $o->p ??= 1; return $o->p; }
foreach (['ternary', 'short_ternary', 'coalesce', 'logical_and', 'sum', 'assignment',
          'cast', 'negation', 'interpolation', 'increment', 'instance', 'parenthesized',
          'element', 'property'] as $fn) {
    echo "$fn:\n";
    $r = &$fn(true);
    echo "  ", get_debug_type($r), "\n";
}
echo "binding a branch does not bind its variable:\n";
$r = &ternary(true); $r = 99; var_dump(ternary(true));
$r = &short_ternary(); $r = 50; var_dump(short_ternary());
$r = &parenthesized(); $r = 7; var_dump(parenthesized());
?>
--EXPECT--
ternary:
  notice: Only variable references should be returned by reference (line 11)
  int
short_ternary:
  notice: Only variable references should be returned by reference (line 12)
  int
coalesce:
  notice: Only variable references should be returned by reference (line 13)
  int
logical_and:
  notice: Only variable references should be returned by reference (line 14)
  bool
sum:
  notice: Only variable references should be returned by reference (line 15)
  int
assignment:
  notice: Only variable references should be returned by reference (line 16)
  int
cast:
  notice: Only variable references should be returned by reference (line 17)
  int
negation:
  notice: Only variable references should be returned by reference (line 18)
  int
interpolation:
  notice: Only variable references should be returned by reference (line 19)
  string
increment:
  notice: Only variable references should be returned by reference (line 20)
  int
instance:
  notice: Only variable references should be returned by reference (line 21)
  stdClass
parenthesized:
  int
element:
  int
property:
  int
binding a branch does not bind its variable:
  notice: Only variable references should be returned by reference (line 11)
  notice: Only variable references should be returned by reference (line 11)
int(1)
  notice: Only variable references should be returned by reference (line 12)
  notice: Only variable references should be returned by reference (line 12)
int(1)
int(7)
