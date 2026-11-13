--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`$a[k] = $u` writes NULL before an error handler's throw on $u leaves, as php does
--DESCRIPTION--
php's element store reads a plain-variable value itself, and an error handler
that throws on its `Undefined variable` does not stop the store: the warning
leaves NULL, the element is written (created, appended or overwritten), and
the exception leaves the opcode after it. A store that then raises its own
Error (a string offset) lets that one out. Here the store was abandoned and
nothing was written.
--FILE--
<?php
set_error_handler(function($n, $m) { throw new Exception($m); });
function show($e) { echo get_class($e), ": ", $e->getMessage(), "\n"; }
function a() { $a = []; try { $a['k'] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
function b() { $a = []; try { $a[] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
function c() { $a = ['k' => 1]; try { $a['k'] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
function d() { $a = []; try { $a['x']['y'] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
function f() { try { $a['k'] = $u; } catch (Exception $e) { show($e); } var_dump($a ?? 'unset'); }
function g() { $a = []; try { $a['k'] .= $u; } catch (Exception $e) { show($e); } var_dump($a); }
function h() { $o = new stdClass; try { $o->a['k'] = $u; } catch (Exception $e) { show($e); } var_dump($o); }
function i() { $a = []; try { $a[null] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
function j() { $a = 'str'; try { $a[0] = $u; } catch (Throwable $e) { show($e); } var_dump($a); }
function k() { $a = new ArrayObject; try { $a['k'] = $u; } catch (Throwable $e) { show($e); } var_dump(count($a)); }
function l() { $a = [1]; try { $a[0] = $u; echo "not here\n"; } finally { echo "finally\n"; } }
function m() { $a = []; try { $a['p'][] = $u; } catch (Exception $e) { show($e); } var_dump($a); }
a(); b(); c(); d(); f(); g(); h(); i(); j(); k();
try { l(); } catch (Exception $e) { echo "outer "; show($e); }
m();
set_error_handler(function($n, $m) { echo "[$m]\n"; return true; });
$z = []; $z['q'] = $u2; var_dump($z);
--EXPECT--
Exception: Undefined variable $u
array(1) {
  ["k"]=>
  NULL
}
Exception: Undefined variable $u
array(1) {
  [0]=>
  NULL
}
Exception: Undefined variable $u
array(1) {
  ["k"]=>
  NULL
}
Exception: Undefined variable $u
array(1) {
  ["x"]=>
  array(1) {
    ["y"]=>
    NULL
  }
}
Exception: Undefined variable $u
array(1) {
  ["k"]=>
  NULL
}
Exception: Undefined array key "k"
array(0) {
}
Exception: Undefined variable $u
object(stdClass)#2 (1) {
  ["a"]=>
  array(1) {
    ["k"]=>
    NULL
  }
}
Exception: Using null as an array offset is deprecated, use an empty string instead
array(0) {
}
Error: Cannot assign an empty string to a string offset
string(3) "str"
Exception: Undefined variable $u
int(1)
finally
outer Exception: Undefined variable $u
Exception: Undefined variable $u
array(1) {
  ["p"]=>
  array(1) {
    [0]=>
    NULL
  }
}
[Undefined variable $u2]
array(1) {
  ["q"]=>
  NULL
}
