--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XPath object cannot be reconstructed by a callback of its own evaluation
--EXTENSIONS--
dom
--FILE--
<?php
class LeafPath extends DOMXPath {}

$tree = new DOMDocument();
$tree->loadXML('<shelf><book>Dune</book><book>Emma</book></shelf>');
$empty = new DOMDocument();
$empty->loadXML('<void/>');

$xp = new LeafPath($tree);
$xp->registerNamespace('php', 'http://php.net/xpath');
$xp->registerPhpFunctions();

function rebind(): string {
    global $xp, $empty;
    try {
        $xp->__construct($empty);
    } catch (Error $e) {
        echo get_class($e), ': ', $e->getMessage(), "\n";
    }
    return 'x';
}
function bail(): string {
    rebind();
    throw new LogicException('left early');
}
function inner(): string {
    global $xp;
    return (string) $xp->evaluate('count(//book)');
}

// the running evaluation keeps its document
var_dump($xp->evaluate('concat(php:function("rebind"), count(//book))'));
// a nested evaluation finishing does not lift the outer one's guard
var_dump($xp->evaluate('concat(php:function("inner"), php:function("rebind"))'));
// a callback that throws still ends the evaluation
try {
    $xp->evaluate('php:function("bail")');
} catch (LogicException $e) {
    echo $e->getMessage(), "\n";
}
// outside any evaluation the constructor works again
$xp->__construct($empty);
var_dump($xp->evaluate('name(/*)'));
?>
--EXPECT--
Error: Cannot call LeafPath::__construct() while an XPath evaluation is in progress
string(2) "x2"
Error: Cannot call LeafPath::__construct() while an XPath evaluation is in progress
string(2) "2x"
Error: Cannot call LeafPath::__construct() while an XPath evaluation is in progress
left early
string(4) "void"
