--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
compact() refuses a list of names that holds itself
--FILE--
<?php
$a = 1; $b = 2;
$self = ['a', null];
$self[1] = &$self;
try { var_dump(compact($self)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$deep = ['a', [['b']]];
$deep[1][0][] = &$deep[1];
try { var_dump(compact($deep)); } catch (Error $e) { echo get_class($e), ': ', $e->getMessage(), "\n"; }
$twice = ['a', ['b']];
var_dump(compact($twice, $twice, [$twice]));
--EXPECT--
Error: Recursion detected
Error: Recursion detected
array(2) {
  ["a"]=>
  int(1)
  ["b"]=>
  int(2)
}
