--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A reconstructed XPath object forgets its prefixes and PHP functions
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$catalog = new DOMDocument();
$catalog->loadXML('<list xmlns:k="urn:kind"><k:item>pen</k:item></list>');

$xp = new DOMXPath($catalog, false);
$xp->registerNamespace('k', 'urn:kind');
$xp->registerNamespace('php', 'http://php.net/xpath');
$xp->registerNamespace('u', 'urn:upper');
$xp->registerPhpFunctions(['ucfirst']);
$xp->registerPhpFunctionNS('urn:upper', 'up', 'strtoupper');
var_dump($xp->registerNodeNamespaces);
var_dump($xp->evaluate('php:function("ucfirst", string(//k:item))'));
var_dump($xp->evaluate('u:up("pen")'));

// a second construct starts from a fresh context
$xp->__construct($catalog);
var_dump($xp->registerNodeNamespaces);
var_dump($xp->evaluate('string(//k:item)'));
var_dump($xp->evaluate('php:function("ucfirst", "pen")'));

// the prefixes come back, the PHP functions do not
$xp->registerNamespace('php', 'http://php.net/xpath');
try {
    $xp->evaluate('php:function("ucfirst", "pen")');
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
$xp->registerNamespace('u', 'urn:upper');
var_dump($xp->evaluate('u:up("pen")'));
?>
--EXPECTF--
bool(false)
string(3) "Pen"
string(3) "PEN"
bool(true)
string(3) "pen"

Warning: DOMXPath::evaluate(): xmlXPathCompOpEval: function function bound to undefined prefix php in %s on line 19
bool(false)
No callbacks were registered

Warning: DOMXPath::evaluate(): xmlXPathCompOpEval: function up not found in %s on line 29

Warning: DOMXPath::evaluate(): Unregistered function in %s on line 29
bool(false)
