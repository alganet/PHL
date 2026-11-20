--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML over a modern document reads its xmlns declarations as attributes in the xmlns namespace
--FILE--
<?php
$x = '<r xmlns="urn:r" xmlns:x="urn:x" a="1"><x:c xmlns:z="urn:z" z:a="1" b="2"/><d xmlns="" e="3"/></r>';
$d = Dom\XMLDocument::createFromString($x);
$s = simplexml_import_dom($d);
var_dump($s);
var_dump((string)$s['xmlns'], isset($s['xmlns']), count($s->attributes()));
echo json_encode($s), "\n";
foreach ($s->attributes() as $k => $v) echo "A $k=$v\n";
foreach ($s->attributes('xmlns', true) as $k => $v) echo "P $k=$v\n";
foreach ($s->attributes('http://www.w3.org/2000/xmlns/') as $k => $v) {
    echo "N $k=$v ", $v->asXML(), "\n";
    var_dump($v->getNamespaces());
}
echo (string)$s->children('urn:x')->c->attributes('xmlns', true)->z, "\n";
var_dump($s->getNamespaces(true), $s->getDocNamespaces(true));
echo "==\n";
foreach ($s->attributes('xmlns', true) as $v) { unset($v[0]); }
echo $d->saveXml(), "\n";
var_dump(isset($s->attributes('xmlns', true)->x));
echo "==\n";
$l = simplexml_load_string('<r xmlns="urn:r" xmlns:x="urn:x" a="1"/>');
var_dump(count($l->attributes()), $l->getNamespaces(true));
--EXPECT--
object(SimpleXMLElement)#2 (2) {
  ["@attributes"]=>
  array(2) {
    ["xmlns"]=>
    string(5) "urn:r"
    ["a"]=>
    string(1) "1"
  }
  ["d"]=>
  object(SimpleXMLElement)#3 (1) {
    ["@attributes"]=>
    array(2) {
      ["xmlns"]=>
      string(0) ""
      ["e"]=>
      string(1) "3"
    }
  }
}
string(5) "urn:r"
bool(true)
int(2)
{"@attributes":{"xmlns":"urn:r","a":"1"},"d":{"@attributes":{"xmlns":"","e":"3"}}}
A xmlns=urn:r
A a=1
P x=urn:x
N xmlns=urn:r xmlns="urn:r"
array(1) {
  [""]=>
  string(29) "http://www.w3.org/2000/xmlns/"
}
N x=urn:x xmlns:x="urn:x"
array(1) {
  ["xmlns"]=>
  string(29) "http://www.w3.org/2000/xmlns/"
}
urn:z
array(4) {
  [""]=>
  string(5) "urn:r"
  ["xmlns"]=>
  string(29) "http://www.w3.org/2000/xmlns/"
  ["x"]=>
  string(5) "urn:x"
  ["z"]=>
  string(5) "urn:z"
}
array(3) {
  [""]=>
  string(5) "urn:r"
  ["x"]=>
  string(5) "urn:x"
  ["z"]=>
  string(5) "urn:z"
}
==
<?xml version="1.0" encoding="UTF-8"?>
<r xmlns="urn:r" a="1"><x:c xmlns:x="urn:x" xmlns:z="urn:z" z:a="1" b="2"/><d xmlns="" e="3"/></r>
bool(false)
==
int(1)
array(1) {
  [""]=>
  string(5) "urn:r"
}
