--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A by-reference array output is emptied before the builtin works, so the old value's destructor reads null
--FILE--
<?php
// a builtin that answers an array through a by-reference parameter empties
// it first: the old value's destructor reads the variable as null
class Spy {
    function __construct(public string $who) {}
    function __destruct() {
        global $out;
        echo $this->who, ": destructor sees ", get_debug_type($out), "\n";
    }
}

$out = [new Spy("preg_match")];
var_dump(preg_match('/(b)/', 'abc', $out), $out);

$out = [new Spy("preg_match_all")];
var_dump(preg_match_all('/b/', 'bb', $out), $out);

$out = [new Spy("parse_str")];
parse_str("k=v", $out);
var_dump($out);

$out = [new Spy("mb_parse_str")];
mb_parse_str("k=w", $out);
var_dump($out);

$out = [new Spy("mb_ereg")];
var_dump(mb_ereg('(c)', 'abc', $out), $out);

$out = [new Spy("getimagesizefromstring")];
var_dump(@getimagesizefromstring("not an image", $out), $out);

$parser = xml_parser_create();
$out = [new Spy("xml_parse_into_struct")];
var_dump(xml_parse_into_struct($parser, "<a/>", $out), count($out));

// a pattern that does not compile leaves the variable alone
$out = [new Spy("bad pattern")];
var_dump(@preg_match('/(/', 'x', $out), count($out));

// the old value is released before the match runs, so a destructor that
// throws is caught with the answer already written
class Boom { function __destruct() { throw new Exception("boom"); } }
$out = [new Boom];
try {
    preg_match('/(z)/', 'xyz', $out);
} catch (Exception $e) {
    echo "caught ", $e->getMessage(), "\n";
}
var_dump($out);
// the variable emptied may also be the input the builtin is still reading
$s = str_repeat("a", 40) . "b";
var_dump(preg_match('/(a+)(b)/', $s, $s), strlen($s[1]));
$q = str_repeat("k", 30) . "=v";
parse_str($q, $q);
var_dump(array_keys($q));
echo "done\n";
--EXPECT--
preg_match: destructor sees null
int(1)
array(2) {
  [0]=>
  string(1) "b"
  [1]=>
  string(1) "b"
}
preg_match_all: destructor sees null
int(2)
array(1) {
  [0]=>
  array(2) {
    [0]=>
    string(1) "b"
    [1]=>
    string(1) "b"
  }
}
parse_str: destructor sees null
array(1) {
  ["k"]=>
  string(1) "v"
}
mb_parse_str: destructor sees null
array(1) {
  ["k"]=>
  string(1) "w"
}
mb_ereg: destructor sees null
bool(true)
array(2) {
  [0]=>
  string(1) "c"
  [1]=>
  string(1) "c"
}
getimagesizefromstring: destructor sees null
bool(false)
array(0) {
}
xml_parse_into_struct: destructor sees null
int(1)
int(1)
bool(false)
int(1)
bad pattern: destructor sees array
caught boom
array(2) {
  [0]=>
  string(1) "z"
  [1]=>
  string(1) "z"
}
int(1)
int(40)
array(1) {
  [0]=>
  string(30) "kkkkkkkkkkkkkkkkkkkkkkkkkkkkkk"
}
done
