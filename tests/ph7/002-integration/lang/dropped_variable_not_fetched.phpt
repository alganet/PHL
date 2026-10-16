--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A plain variable whose answer is dropped is not fetched, and not defined
--DESCRIPTION--
php compiles a plain variable in a position whose answer is dropped -- a
statement `$x;`, a `for` init or step clause, the left operand of a comma -- to
no fetch at all: it says nothing and defines nothing. This engine loaded it in
the creating mode an assignment target uses, so the variable was defined as null
afterwards (get_defined_vars() and $GLOBALS listed it), and a comma's left
operand in a `for` condition warned "Undefined variable".
--FILE--
<?php
/* A plain variable whose answer is dropped -- a statement `$x;`, a `for` init or
 * step clause, the left of a comma -- is never fetched in php: no warning, and
 * nothing defined. What IS read still warns: the last element of a `for`
 * condition, an element, a property. */
set_error_handler(function ($no, $msg, $file, $line) { echo "  warning: $msg (line $line)\n"; return true; });
function statement() { $x; ($y); return array_keys(get_defined_vars()); }
function for_clauses() { for ($i, $j; false; $k) {} return array_keys(get_defined_vars()); }
function condition_list() { for (; $first, $last; ) {} return array_keys(get_defined_vars()); }
function still_read() { $a = []; $a['nokey']; $o = new stdClass; $o->nope; return array_keys(get_defined_vars()); }
function defined_one() { $v = 5; $v; return $v; }
foreach (['statement', 'for_clauses', 'condition_list', 'still_read', 'defined_one'] as $fn) {
    echo "$fn:\n";
    $r = $fn();
    echo "  ", json_encode($r), "\n";
}
$top;
var_dump(array_key_exists('top', $GLOBALS));
?>
--EXPECT--
statement:
  []
for_clauses:
  []
condition_list:
  warning: Undefined variable $last (line 9)
  []
still_read:
  warning: Undefined array key "nokey" (line 10)
  warning: Undefined property: stdClass::$nope (line 10)
  ["a","o"]
defined_one:
  5
bool(false)
