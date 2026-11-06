--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An XPath result node from another document keeps that document as its owner
--EXTENSIONS--
dom
--FILE--
<?php
$menu = new DOMDocument();
$menu->loadXML('<menu><dish>soup</dish></menu>');
$pantry = new DOMDocument();
$pantry->loadXML('<pantry><jar>salt</jar><jar>rice</jar></pantry>');

$xp = new DOMXPath($menu);
$xp->registerNamespace('php', 'http://php.net/xpath');
$xp->registerPhpFunctions();

// the returned object is a temporary: nothing else holds it
function shelf() {
    global $pantry;
    return $pantry->documentElement;
}

function owner(DOMNode $n): string {
    global $menu, $pantry;
    return match ($n->ownerDocument) { $menu => 'menu', $pantry => 'pantry', default => '?' };
}

foreach ([
    'php:function("shelf")',
    'php:function("shelf")/jar',
    'php:function("shelf") | //dish',
] as $expr) {
    echo $expr, "\n";
    foreach ($xp->query($expr) as $node) {
        echo '  ', $node->nodeName, ' ', $node->textContent, ' of ', owner($node), "\n";
    }
}
var_dump($xp->evaluate('php:function("shelf")')->item(0) === $pantry->documentElement);
?>
--EXPECT--
php:function("shelf")
  pantry saltrice of pantry
php:function("shelf")/jar
  jar salt of pantry
  jar rice of pantry
php:function("shelf") | //dish
  pantry saltrice of pantry
  dish soup of menu
bool(true)
