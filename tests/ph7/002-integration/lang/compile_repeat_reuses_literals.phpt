--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Compiling the same code again -- eval() in a loop, a file included again and again -- reuses its literals and the included file's name, so it does not grow memory; the values those literals and names answer are unchanged
--FILE--
<?php
function flat($fn) {
    for ($i = 0; $i < 300; $i++) { $fn(); }
    $m = memory_get_usage();
    for ($i = 0; $i < 3000; $i++) { $fn(); }
    return memory_get_usage() - $m > 32768 ? 'grows' : 'flat';
}
echo 'eval of the same code: ', flat(fn() => eval('if (1) { $a = 42; $b = "plain"; $c = \'single\'; } return 3;')), "\n";
$f = __DIR__ . '/compile_repeat_inc.php';
file_put_contents($f, "inline text<?php return [__FILE__ === \$GLOBALS['rf'], 7, \"seven\"];\n");
$rf = realpath($f);   /* __FILE__ is the canonical name (backslashes on Windows) */
echo 'include of the same file: ', flat(function () use ($f) { ob_start(); include $f; ob_end_clean(); }), "\n";
/* what the shared literals and names answer is unchanged */
var_dump(eval('return [1, 1, -1, PHP_INT_MAX, "a", "a", \'a\', "a\tb"];'));
ob_start();
$r = include $f;
$text = ob_get_clean();
var_dump($text, $r, count(array_filter(get_included_files(), fn($p) => $p === realpath($f))));
unlink($f);
--EXPECT--
eval of the same code: flat
include of the same file: flat
array(8) {
  [0]=>
  int(1)
  [1]=>
  int(1)
  [2]=>
  int(-1)
  [3]=>
  int(9223372036854775807)
  [4]=>
  string(1) "a"
  [5]=>
  string(1) "a"
  [6]=>
  string(1) "a"
  [7]=>
  string(3) "a	b"
}
string(11) "inline text"
array(3) {
  [0]=>
  bool(true)
  [1]=>
  int(7)
  [2]=>
  string(5) "seven"
}
int(1)
