--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
get_browser() keeps a numeric property name a STRING key
--INI--
browscap=tests/ph7/002-integration/function/get_browser_numeric_keys.ini
--FILE--
<?php
// php fills the result with zend_hash_str_update, so a browscap name such as
// `1` stays the string key "1", and $a[1] / $a["1"] do not find it; the parent
// chain adds only the names the child does not hold (zend_hash_str_exists).
$a = get_browser('Mozilla Test agent', true);
var_dump($a[1] ?? 'miss', $a['1'] ?? 'miss', array_key_exists(1, $a), array_key_exists('1', $a), isset($a[2]));
var_export($a); echo "\n";
echo serialize($a), "\n", json_encode($a), "\n";
$u = unserialize(serialize($a)); var_dump($u[1] ?? 'miss');
$o = (object)$a; var_dump($o->{'1'} ?? 'miss');
foreach ($a as $k => $v) echo gettype($k), ":$k=$v ";
echo "\n"; var_dump(array_keys($a));
$a[1] = 'new'; var_dump(count($a));
?>
--EXPECT--
string(4) "miss"
string(4) "miss"
bool(false)
bool(false)
bool(false)
array (
  'browser_name_regex' => '~^.*test.*$~',
  'browser_name_pattern' => '*Test*',
  'parent' => 'Mid',
  'browser' => 'Test',
  '1' => 'child',
  '2' => 'midtwo',
  '3' => 'defthree',
)
a:7:{s:18:"browser_name_regex";s:12:"~^.*test.*$~";s:20:"browser_name_pattern";s:6:"*Test*";s:6:"parent";s:3:"Mid";s:7:"browser";s:4:"Test";s:1:"1";s:5:"child";s:1:"2";s:6:"midtwo";s:1:"3";s:8:"defthree";}
{"browser_name_regex":"~^.*test.*$~","browser_name_pattern":"*Test*","parent":"Mid","browser":"Test","1":"child","2":"midtwo","3":"defthree"}
string(5) "child"
string(5) "child"
string:browser_name_regex=~^.*test.*$~ string:browser_name_pattern=*Test* string:parent=Mid string:browser=Test string:1=child string:2=midtwo string:3=defthree 
array(7) {
  [0]=>
  string(18) "browser_name_regex"
  [1]=>
  string(20) "browser_name_pattern"
  [2]=>
  string(6) "parent"
  [3]=>
  string(7) "browser"
  [4]=>
  string(1) "1"
  [5]=>
  string(1) "2"
  [6]=>
  string(1) "3"
}
int(8)
