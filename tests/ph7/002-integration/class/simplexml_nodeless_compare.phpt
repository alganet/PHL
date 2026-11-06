--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Two SimpleXMLElements standing on no node are not equal unless they share a document
--EXTENSIONS--
simplexml
--FILE--
<?php
class Deferred extends SimpleXMLElement {
    public function __construct() {}
}
$a = new Deferred();
$b = new Deferred();
var_dump($a == $a, $a == $b, $a != $b, $a === $b);

$root = simplexml_load_string('<r/>');
var_dump($a == $root, $root == $a);

// node-less objects over two different documents are not
$doc = @simplexml_load_string('text', 'SimpleXMLElement', LIBXML_RECOVER);
$other = @simplexml_load_string('text', 'SimpleXMLElement', LIBXML_RECOVER);
var_dump($doc == $doc, $doc == $other, $doc == $a);
?>
--EXPECT--
bool(true)
bool(false)
bool(true)
bool(false)
bool(false)
bool(false)
bool(true)
bool(false)
bool(false)
