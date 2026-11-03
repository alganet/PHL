--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize(): the allowed_classes option holds inside a legacy C: payload of ArrayObject or SplObjectStorage
--FILE--
<?php
/* ArrayObject and SplObjectStorage still read their legacy `C:` form: a
 * payload of their own, read back while the outer unserialize() runs. php
 * reads it in that call's context, so its allowed_classes holds there too.
 * This engine read it with every class allowed, so a class the caller had
 * refused came back built. Called by a script directly, those readers still
 * allow everything. */
class NpkA {}
class NpkB {}
function npk_custom(string $class, string $payload): string {
    return 'C:' . strlen($class) . ':"' . $class . '":' . strlen($payload) . ':{' . $payload . '}';
}
$npkAo = npk_custom('ArrayObject', 'x:i:0;a:2:{i:0;O:4:"NpkA":0:{}i:1;O:4:"NpkB":0:{}};m:a:0:{}');
var_dump(unserialize($npkAo, ['allowed_classes' => ['ArrayObject']]));
var_dump(unserialize($npkAo, ['allowed_classes' => ['ArrayObject', 'NpkB']]));
$npkOs = npk_custom('SplObjectStorage', 'x:i:1;O:4:"NpkA":0:{},O:4:"NpkB":0:{};m:a:0:{}');
var_dump(unserialize($npkOs, ['allowed_classes' => ['SplObjectStorage', 'NpkA']]));
$npkDirect = new ArrayObject;
$npkDirect->unserialize('x:i:0;a:1:{i:0;O:4:"NpkA":0:{}};m:a:0:{}');
var_dump($npkDirect);
?>
--EXPECT--
object(ArrayObject)#1 (1) {
  ["storage":"ArrayObject":private]=>
  array(2) {
    [0]=>
    object(__PHP_Incomplete_Class)#2 (1) {
      ["__PHP_Incomplete_Class_Name"]=>
      string(4) "NpkA"
    }
    [1]=>
    object(__PHP_Incomplete_Class)#3 (1) {
      ["__PHP_Incomplete_Class_Name"]=>
      string(4) "NpkB"
    }
  }
}
object(ArrayObject)#1 (1) {
  ["storage":"ArrayObject":private]=>
  array(2) {
    [0]=>
    object(__PHP_Incomplete_Class)#3 (1) {
      ["__PHP_Incomplete_Class_Name"]=>
      string(4) "NpkA"
    }
    [1]=>
    object(NpkB)#2 (0) {
    }
  }
}
object(SplObjectStorage)#1 (1) {
  ["storage":"SplObjectStorage":private]=>
  array(1) {
    [0]=>
    array(2) {
      ["obj"]=>
      object(NpkA)#2 (0) {
      }
      ["inf"]=>
      object(__PHP_Incomplete_Class)#3 (1) {
        ["__PHP_Incomplete_Class_Name"]=>
        string(4) "NpkB"
      }
    }
  }
}
object(ArrayObject)#1 (1) {
  ["storage":"ArrayObject":private]=>
  array(1) {
    [0]=>
    object(NpkA)#3 (0) {
    }
  }
}
