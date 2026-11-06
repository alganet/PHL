--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML text resolves entity references through their declarations
--EXTENSIONS--
simplexml
--FILE--
<?php
$xml = <<<XML
<?xml version="1.0"?>
<!DOCTYPE doc [
  <!ENTITY sp "&#38;#x20;">
  <!ENTITY word "middle">
]>
<doc label="a&sp;b&sp;c" title="x&word;y">head&word;tail<kid>inner</kid>&sp;end</doc>
XML;
$sxe = simplexml_load_string($xml);
var_dump((string) $sxe['label'], (string) $sxe['title'], (string) $sxe);
var_dump($sxe['label']);
var_dump(array_values((array) $sxe->attributes())[0]);
?>
--EXPECT--
string(5) "a b c"
string(8) "xmiddley"
string(18) "headmiddletail end"
object(SimpleXMLElement)#2 (1) {
  [0]=>
  string(5) "a b c"
}
array(2) {
  ["label"]=>
  string(5) "a b c"
  ["title"]=>
  string(8) "xmiddley"
}
