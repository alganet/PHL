--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM node list's iterator cannot be rewound once it has moved
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$doc->loadXML('<crate a="1" b="2"><jar/><jar/><jar/></crate>');
$jars = $doc->getElementsByTagName('jar');

// IteratorIterator holds one InternalIterator across both counts
$wrapped = new IteratorIterator($jars);
echo iterator_count($wrapped), "\n";
try {
    echo iterator_count($wrapped), "\n";
} catch (Error $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}

// rewinding before any next() is allowed, as often as wanted
$it = $jars->getIterator();
$it->rewind();
$it->rewind();
var_dump($it->key());
$it->next();
try {
    $it->rewind();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}

// the same for an attribute map; a fresh getIterator() always starts over
$attrs = $doc->documentElement->attributes->getIterator();
foreach ($attrs as $name => $attr) {
    echo $name, ' ';
}
echo "\n";
try {
    $attrs->rewind();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
echo iterator_count($jars->getIterator()), ' ', iterator_count($jars->getIterator()), "\n";
foreach ($jars as $i => $jar) {}
foreach ($jars as $i => $jar) {}
echo $i, "\n";
?>
--EXPECT--
3
Error: Iterator does not support rewinding
int(0)
Iterator does not support rewinding
a b 
Iterator does not support rewinding
3 3
2
