--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
RecursiveIteratorIterator forwards an unknown method to the current sub-iterator
--FILE--
<?php
// RecursiveIteratorIterator forwards a method it does not have to the
// sub-iterator at the current depth, as the IteratorIterator family forwards
// to its inner one -- so getSubPathname() reaches RecursiveDirectoryIterator.
$root = sys_get_temp_dir() . '/phl_rii_fwd_' . getmypid();
@mkdir("$root/b", 0777, true);
touch("$root/x.txt"); touch("$root/b/y.txt");
$it = new RecursiveIteratorIterator(new RecursiveDirectoryIterator($root, FilesystemIterator::SKIP_DOTS), RecursiveIteratorIterator::SELF_FIRST);
$r = [];
foreach ($it as $f) { $r[] = str_replace('\\', '/', $it->getSubPathname()) . '|' . $it->getSubPath() . '|' . $it->getDepth(); }
sort($r);
print_r($r);
class Inner extends RecursiveArrayIterator { function hello($x) { return "hello $x at " . $this->key(); } }
$rii = new RecursiveIteratorIterator(new Inner([1, [2, 3]]));
foreach ($rii as $v) { echo $v, ' ', $rii->hello($rii->getDepth()), "\n"; }
$ii = new IteratorIterator(new Inner([1, 2]));
$ii->rewind(); var_dump($ii->hello('w'));
try { $rii->nope(); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
unlink("$root/b/y.txt"); unlink("$root/x.txt"); rmdir("$root/b"); rmdir($root);
--EXPECT--
Array
(
    [0] => b/y.txt|b|1
    [1] => b||0
    [2] => x.txt||0
)
1 hello 0 at 0
2 hello 1 at 0
3 hello 1 at 1
string(12) "hello w at 0"
Error: Call to undefined method RecursiveIteratorIterator::nope()
