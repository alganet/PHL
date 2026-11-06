--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
RecursiveIteratorIterator reads a SimpleXML level with no cursor as null
--EXTENSIONS--
simplexml
--FILE--
<?php
$tree = new SimpleXMLIterator('<r><a><b>1</b></a><c>2</c></r>');
$walk = new RecursiveIteratorIterator($tree);

// before any rewind the level has no cursor: null, not an Error
var_dump($walk->current(), $walk->key());

foreach ($walk as $name => $leaf) {
    echo $name, '=', $leaf, "\n";
}
// and once the walk ran out
var_dump($walk->valid(), $walk->current(), $walk->key());

// the methods themselves still refuse
try {
    $tree->current();
} catch (Error $e) {
    echo $e->getMessage(), "\n";
}
?>
--EXPECT--
NULL
NULL
b=1
c=2
bool(false)
NULL
NULL
Iterator not initialized or already consumed
