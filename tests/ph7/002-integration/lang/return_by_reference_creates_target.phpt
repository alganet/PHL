--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference return creates an undefined variable, element or property
--DESCRIPTION--
php fetches the operand of a `return` in a function declared `&` for writing,
the way the source of `$r = &...` is fetched: what does not exist yet is
created, without a warning, and the caller's reference is bound to it. This
engine read the operand instead, so it warned "Undefined variable" or
"Undefined array key", noticed "Only variable references should be returned by
reference", and bound the caller to a detached null.
--FILE--
<?php
/* A function declared `&` fetches its return operand for WRITING: an undefined
 * variable, a missing element or a missing property is created, silently, and
 * the caller's reference is bound to it. Reading it instead warned, then noticed
 * that no variable was returned, and bound the caller to a copy. */
function &undefined_var() { return $r; }
function &missing_key() { $arr = []; return $arr['k']; }
function &missing_nested_key() { $arr = []; return $arr['k']['j']; }
function &static_key() { static $c = []; return $c['n']; }
#[AllowDynamicProperties]
class Holder {
    public array $items = [];
    public static array $shared = [];
    function &item($k) { return $this->items[$k]; }
    function &prop() { return $this->extra; }
    static function &sharedItem($k) { return self::$shared[$k]; }
}
function &global_key() { return $GLOBALS['made']; }
function &offset() { $o = new ArrayObject([]); return $o['k']; }

$x = &undefined_var(); var_dump($x);
$x = &missing_key(); var_dump($x);
$x = &missing_nested_key(); var_dump($x);
$x = &static_key(); $x = 'kept'; $y = &static_key(); var_dump($y);
$h = new Holder;
$x = &$h->item('a'); $x = 1; var_dump($h->items);
$x = &$h->prop(); $x = 2; var_dump($h->extra);
$x = &Holder::sharedItem('s'); $x = 3; var_dump(Holder::$shared);
$x = &global_key(); var_dump(array_key_exists('made', $GLOBALS));
$x = &offset(); var_dump($x);
function &k() { $v = 5; return $v; }
$x = &k(); var_dump($x);
?>
--EXPECT--
NULL
NULL
NULL
string(4) "kept"
array(1) {
  ["a"]=>
  &int(1)
}
int(2)
array(1) {
  ["s"]=>
  &int(3)
}
bool(true)
NULL
int(5)
