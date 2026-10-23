--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_substr() refuses PHP_INT_MIN as $start or $length (the one value whose negation does not exist), $start first; PHP_INT_MIN + 1 and the other mb functions' offsets take it as any other value
--SKIPIF--
<?php if (!extension_loaded('mbstring')) die('skip mbstring required'); ?>
--FILE--
<?php
$m = PHP_INT_MIN;
$calls = [
  'start' => fn() => mb_substr("abc", $m),
  'length' => fn() => mb_substr("abc", 0, $m),
  'both' => fn() => mb_substr("abc", $m, $m),
  'ucs2 start' => fn() => mb_substr("abc", $m, null, 'UCS-2'),
  'min+1' => fn() => mb_substr("abc", $m + 1),
  'length min+1' => fn() => mb_substr("abc", 0, $m + 1),
  'strcut' => fn() => mb_strcut("abc", $m),
  'strpos' => fn() => mb_strpos("abc", "b", $m),
];
foreach ($calls as $k => $f) {
  try { $r = var_export($f(), true); } catch (\Throwable $e) { $r = get_class($e) . ': ' . $e->getMessage(); }
  echo $k, ": ", $r, "\n";
}
--EXPECT--
start: ValueError: mb_substr(): Argument #2 ($start) must be between -9223372036854775807 and 9223372036854775807
length: ValueError: mb_substr(): Argument #3 ($length) must be between -9223372036854775807 and 9223372036854775807
both: ValueError: mb_substr(): Argument #2 ($start) must be between -9223372036854775807 and 9223372036854775807
ucs2 start: ValueError: mb_substr(): Argument #2 ($start) must be between -9223372036854775807 and 9223372036854775807
min+1: 'abc'
length min+1: ''
strcut: 'abc'
strpos: ValueError: mb_strpos(): Argument #3 ($offset) must be contained in argument #1 ($haystack)
