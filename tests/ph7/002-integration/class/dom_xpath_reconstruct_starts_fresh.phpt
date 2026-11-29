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
// libxml words a failed XPath function call its own way (2.9: two warnings,
// "xmlXPathCompOpEval: ..." then "Unregistered function"; 2.13+: one), and php
// passes its build's words on; what is pinned is THAT the call warned
$warned = false;
set_error_handler(function ($no, $str) use (&$warned) { $warned = $no === E_WARNING; return true; });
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
echo 'warned: ', var_export($warned, true), "\n"; $warned = false;

// the prefixes come back, the PHP functions do not
$xp->registerNamespace('php', 'http://php.net/xpath');
try {
    $xp->evaluate('php:function("ucfirst", "pen")');
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
$xp->registerNamespace('u', 'urn:upper');
var_dump($xp->evaluate('u:up("pen")'));
echo 'warned: ', var_export($warned, true), "\n";
?>
--EXPECT--
bool(false)
string(3) "Pen"
string(3) "PEN"
bool(true)
string(3) "pen"
bool(false)
warned: true
No callbacks were registered
bool(false)
warned: true
