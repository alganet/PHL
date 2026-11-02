--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
getTraceAsString() reads a rewritten trace the way php does: warned fields and [unknown] placeholders
--FILE--
<?php
set_error_handler(function ($no, $msg, $file, $line) { echo "  warning: $msg (line $line)\n"; return true; });
$e = new Exception("boom");
$ref = new ReflectionProperty(Exception::class, 'trace');
$cases = [
    'line not an int' => [['file' => 'a.php', 'line' => '7', 'function' => 'f']],
    'file as int' => [['file' => 12, 'line' => 3, 'function' => 'f']],
    'no file, a line' => [['line' => 3, 'class' => 'C', 'type' => '::', 'function' => 'm']],
    'string key frame' => ['x' => ['function' => 'g'], 5 => 'not a frame'],
    'args as string' => [['function' => 'h', 'args' => 'a,b']],
    'args with a name' => [['function' => 'h', 'args' => [1, 'k' => 2]]],
    'NUL in function' => [['function' => "fn\0tail", 'class' => "K\0x", 'type' => "->\0y"]],
    'empty args' => [['function' => 'h', 'args' => []]],
];
foreach ($cases as $label => $trace) {
    echo "$label:\n";
    $ref->setValue($e, $trace);
    var_dump($e->getTraceAsString());
}
$ref->setValue($e, [null, ['function' => 'last', 'class' => false]]);
echo preg_replace('~ in \S+:\d+~', ' in F:L', (string) $e), "\n";
--EXPECT--
line not an int:
  warning: Line is not an int (line 18)
string(26) "#0 a.php(0): f()
#1 {main}"
file as int:
  warning: File name is not a string (line 18)
string(32) "#0 [unknown file]: f()
#1 {main}"
no file, a line:
string(40) "#0 [internal function]: C::m()
#1 {main}"
string key frame:
  warning: Expected array for frame 5 (line 18)
string(37) "#0 [internal function]: g()
#1 {main}"
args as string:
  warning: args element is not an array (line 18)
string(37) "#0 [internal function]: h()
#1 {main}"
args with a name:
string(44) "#0 [internal function]: h(1, k: 2)
#1 {main}"
NUL in function:
string(41) "#0 [internal function]: K->fn()
#1 {main}"
empty args:
string(37) "#0 [internal function]: h()
#1 {main}"
  warning: Expected array for frame 0 (line 21)
  warning: Value for class is not a string (line 21)
Exception: boom in F:L
Stack trace:
#0 [internal function]: [unknown]last()
#1 {main}
