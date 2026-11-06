--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOMXPath subclass that never ran the parent constructor has no context
--EXTENSIONS--
dom
--FILE--
<?php
class LazyPath extends DOMXPath {
    public function __construct() {}
    public function bind(DOMDocument $doc): void { parent::__construct($doc); }
}

$path = new LazyPath();
var_dump($path->registerNodeNamespaces);

try {
    var_dump($path->document);
} catch (DOMException $e) {
    echo get_class($e), ' ', $e->getCode(), ': ', $e->getMessage(), "\n";
}
foreach (['evaluate', 'query'] as $method) {
    try {
        $path->$method('1 + 1');
    } catch (Error $e) {
        echo $method, ': ', get_class($e), ': ', $e->getMessage(), "\n";
    }
}
try {
    $path->registerNamespace('p', 'urn:p');
} catch (Error $e) {
    echo 'registerNamespace: ', $e->getMessage(), "\n";
}

// constructing it properly afterwards gives it one
$doc = new DOMDocument();
$doc->loadXML('<n/>');
$path->bind($doc);
var_dump($path->evaluate('count(/n)'));
?>
--EXPECT--
bool(true)
DOMException 11: Invalid State Error
evaluate: Error: Invalid XPath Context
query: Error: Invalid XPath Context
registerNamespace: Invalid XPath Context
float(1)
