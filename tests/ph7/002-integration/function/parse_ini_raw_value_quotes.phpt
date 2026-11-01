--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
INI_SCANNER_RAW ends an unquoted value at its first semicolon and treats only a leading double quote as quoting
--FILE--
<?php
$ini = <<<'END'
a = foo"bar ; "ok
b = x'y ; z'w
c = "q;r" ; tail
d = plain ; comment
e = 'single;quoted' ; t
f = mid"dle
g = "open ; never closed
END;
var_dump(parse_ini_string($ini, false, INI_SCANNER_RAW));
var_dump(parse_ini_string("k = \"a;b\" ; c\nm = n\"o;p\"\n", false, INI_SCANNER_NORMAL));

--EXPECT--
array(7) {
  ["a"]=>
  string(7) "foo"bar"
  ["b"]=>
  string(3) "x'y"
  ["c"]=>
  string(3) "q;r"
  ["d"]=>
  string(5) "plain"
  ["e"]=>
  string(7) "'single"
  ["f"]=>
  string(7) "mid"dle"
  ["g"]=>
  string(5) ""open"
}
array(2) {
  ["k"]=>
  string(3) "a;b"
  ["m"]=>
  string(4) "no;p"
}
