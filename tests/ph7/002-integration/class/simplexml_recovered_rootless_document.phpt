--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A recovered SimpleXML document with no root element is an object standing on no node
--EXTENSIONS--
simplexml
--FILE--
<?php
// a recovering parse of text with no element at all still makes a document
$doc = @simplexml_load_string('just text', 'SimpleXMLElement', LIBXML_RECOVER);
var_dump(get_class($doc));
var_dump($doc->getDocNamespaces());
var_dump((string) $doc);
foreach (['getName', 'asXML', 'count'] as $method) {
    try {
        $doc->$method();
    } catch (Error $e) {
        echo $method, ': ', $e->getMessage(), "\n";
    }
}
try {
    $doc->getDocNamespaces(false, false);
} catch (Error $e) {
    echo 'getDocNamespaces from the node: ', $e->getMessage(), "\n";
}

// the constructor takes the same document instead of throwing
$built = @new SimpleXMLElement('<?xml version="1.0"?>', LIBXML_RECOVER);
var_dump($built->getDocNamespaces());

// without recovery there is no document to answer
var_dump(@simplexml_load_string('just text'));
try {
    @new SimpleXMLElement('just text');
} catch (Exception $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
string(16) "SimpleXMLElement"
bool(false)
string(0) ""
getName: SimpleXMLElement is not properly initialized
asXML: SimpleXMLElement is not properly initialized
count: SimpleXMLElement is not properly initialized
getDocNamespaces from the node: SimpleXMLElement is not properly initialized
bool(false)
bool(false)
String could not be parsed as XML
