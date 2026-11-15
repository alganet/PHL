--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
unserialize() takes an R: back-reference to the outermost array or object
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
// php makes the value it is still building a reference, binds the element to
// it, and unwraps the result: the element is a reference to the very array
// (or object) returned. Only a number that names nothing usable is refused.
foreach (['a:1:{s:1:"k";R:1;}', 'a:2:{i:0;i:5;i:1;R:1;}', 'a:2:{i:0;R:1;i:1;s:1:"z";}',
          'O:8:"stdClass":1:{s:1:"a";R:1;}', 'O:8:"stdClass":2:{s:1:"a";R:1;s:1:"b";r:1;}',
          'a:1:{i:0;a:1:{i:0;R:1;}}', 'a:1:{i:0;O:8:"stdClass":1:{s:1:"p";R:1;}}',
          'R:1;', 'a:1:{i:0;R:0;}', 'a:1:{i:0;R:3;}', 'a:1:{s:1:"k";R:2;}'] as $s) {
    echo "== $s\n";
    $v = unserialize($s);
    var_dump($v);
    if (is_array($v)) {
        $k = array_key_first($v);
        if (is_array($v[$k])) {
            // the element shares the array returned until a write separates it
            echo count($v[$k]), ' ', array_key_last($v[$k]) === array_key_last($v) ? 'same' : 'other', "\n";
            $v[$k]['added'] = 2;
            echo count($v), ' ', count($v[$k]), "\n";
        }
    } elseif (is_object($v)) {
        $v->q = 9;
        echo isset($v->a->q) ? "shared\n" : "apart\n";
    }
}
?>
--EXPECTF--
== a:1:{s:1:"k";R:1;}
array(1) {
  ["k"]=>
  *RECURSION*
}
1 same
1 2
== a:2:{i:0;i:5;i:1;R:1;}
array(2) {
  [0]=>
  int(5)
  [1]=>
  *RECURSION*
}
== a:2:{i:0;R:1;i:1;s:1:"z";}
array(2) {
  [0]=>
  *RECURSION*
  [1]=>
  string(1) "z"
}
2 same
2 3
== O:8:"stdClass":1:{s:1:"a";R:1;}
object(stdClass)#1 (1) {
  ["a"]=>
  *RECURSION*
}
shared
== O:8:"stdClass":2:{s:1:"a";R:1;s:1:"b";r:1;}
object(stdClass)#2 (2) {
  ["a"]=>
  *RECURSION*
  ["b"]=>
  *RECURSION*
}
shared
== a:1:{i:0;a:1:{i:0;R:1;}}
array(1) {
  [0]=>
  array(1) {
    [0]=>
    *RECURSION*
  }
}
1 same
1 2
== a:1:{i:0;O:8:"stdClass":1:{s:1:"p";R:1;}}
array(1) {
  [0]=>
  object(stdClass)#3 (1) {
    ["p"]=>
    *RECURSION*
  }
}
== R:1;

Warning: unserialize(): Error at offset 4 of 4 bytes in %s on line 10
bool(false)
== a:1:{i:0;R:0;}

Warning: unserialize(): Error at offset 13 of 14 bytes in %s on line 10
bool(false)
== a:1:{i:0;R:3;}

Warning: unserialize(): Error at offset 13 of 14 bytes in %s on line 10
bool(false)
== a:1:{s:1:"k";R:2;}

Warning: unserialize(): Error at offset 17 of 18 bytes in %s on line 10
bool(false)
