--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMElement::toggleAttribute() lowercases the name in a loadHTML document
--EXTENSIONS--
dom
--FILE--
<?php
$page = new DOMDocument();
$page->loadHTML('<button Data-Kind="ok">go</button>');
$button = $page->getElementsByTagName('button')[0];

// toggling ON writes the lowercase name
var_dump($button->toggleAttribute('DISABLED'));
echo $page->saveHTML($button), "\n";
// ...and toggling OFF finds it under any spelling
var_dump($button->toggleAttribute('Disabled'));
echo $page->saveHTML($button), "\n";

// setAttribute() keeps its spelling, so toggling that name misses it
$button->setAttribute('LOUD', 'yes');
var_dump($button->toggleAttribute('LOUD', true));
echo $page->saveHTML($button), "\n";

// an XML document folds nothing
$data = new DOMDocument();
$data->loadXML('<button/>');
var_dump($data->documentElement->toggleAttribute('DISABLED'));
echo $data->saveXML($data->documentElement), "\n";
?>
--EXPECT--
bool(true)
<button data-kind="ok" disabled>go</button>
bool(false)
<button data-kind="ok">go</button>
bool(true)
<button data-kind="ok" LOUD="yes" loud="">go</button>
bool(true)
<button DISABLED=""/>
