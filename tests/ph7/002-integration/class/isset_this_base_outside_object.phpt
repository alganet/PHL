--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
isset() and empty() of a member or offset of $this throw outside object context
--FILE--
<?php
function t($f) { try { var_dump($f()); } catch (Error $e) { echo get_class($e), ": ", $e->getMessage(), "\n"; } }
t(fn() => isset($this));
t(fn() => isset($this->a));
t(fn() => isset($this->a->b));
t(fn() => isset($this[0]));
t(fn() => isset($this->a[0]));
t(fn() => empty($this));
t(fn() => empty($this->a));
t(fn() => empty($this[0]));
t(fn() => $this->a ?? 'd');
t(fn() => $this[0] ?? 'd');
t(fn() => $this ?? 'd');
class K { static function s() { return [isset($this->a)]; } static function s2() { return $this->a ?? 'd'; } }
t(fn() => K::s());
t(fn() => K::s2());
t(static function() { return isset($this->a); });
t(fn() => isset($this?->a));
t(fn() => isset($this::$s));
t(fn() => empty($this::$s));
class W { public $a = 1; public $arr = [1]; static $s = 2; function m() { return [isset($this->a), isset($this->zz), empty($this->a), isset($this->arr[0]), empty($this->arr[5]), $this->zz ?? 'd', isset($this::$s), isset($this?->a)]; } }
var_dump((new W)->m());

--EXPECT--
bool(false)
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
bool(true)
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
Error: Using $this when not in object context
array(8) {
  [0]=>
  bool(true)
  [1]=>
  bool(false)
  [2]=>
  bool(false)
  [3]=>
  bool(true)
  [4]=>
  bool(true)
  [5]=>
  string(1) "d"
  [6]=>
  bool(true)
  [7]=>
  bool(true)
}
