--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
debug_backtrace() orders a method frame's keys as php does: file, line, function, class, object, type, args -- the object between the class and the call type -- for a direct call, a callback and an engine call alike
--FILE--
<?php
class C {
  function m() { return array_map(fn($f) => implode(',', array_keys($f)), debug_backtrace()); }
  static function s() { return array_map(fn($f) => implode(',', array_keys($f)), debug_backtrace()); }
  function __toString(): string { echo json_encode(array_map(fn($f) => implode(',', array_keys($f)), debug_backtrace())), "\n"; return ""; }
  function cb($x) { return array_map(fn($f) => implode(',', array_keys($f)), debug_backtrace()); }
}
$c = new C;
echo json_encode($c->m()), "\n", json_encode(C::s()), "\n";
$x = (string)$c;
echo json_encode(array_map([$c, 'cb'], [1])[0]), "\n";
echo json_encode(call_user_func([$c, 'cb'], 1)), "\n";
function f() { return array_map(fn($f) => implode(',', array_keys($f)), debug_backtrace()); }
echo json_encode(f()), "\n";
--EXPECT--
["file,line,function,class,object,type,args"]
["file,line,function,class,type,args"]
["file,line,function,class,object,type,args"]
["function,class,object,type,args","file,line,function,args"]
["file,line,function,class,object,type,args"]
["file,line,function,args"]
