--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMImplementation::createDocumentType() refuses a percent-encoded NUL in the name
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$impl = new DOMImplementation();
var_dump($impl->createDocumentType('file:///srv/catalog.dtd%00.txt'));
var_dump($impl->createDocumentType('note%00', 'pub', 'sys'));

// a percent sign alone, or another escape, is a name like any other
foreach (['50%', 'note%20book', 'file:///srv/catalog.dtd'] as $name) {
    $dt = $impl->createDocumentType($name);
    var_dump($dt->name);
}
?>
--EXPECTF--

Warning: DOMImplementation::createDocumentType(): URI must not contain percent-encoded NUL bytes in %s on line 3
bool(false)

Warning: DOMImplementation::createDocumentType(): URI must not contain percent-encoded NUL bytes in %s on line 4
bool(false)
string(3) "50%%"
string(11) "note%%20book"
string(23) "file:///srv/catalog.dtd"
