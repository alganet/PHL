--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Reading prefix on a php 8.4 document or doctype does not read past the node
--EXTENSIONS--
dom
--FILE--
<?php
$page = Dom\HTMLDocument::createFromString('<!DOCTYPE html><p>hi</p>');
$data = Dom\XMLDocument::createFromString('<!DOCTYPE list><list/>');
foreach ([$page, $page->doctype, $data, $data->doctype] as $node) {
    var_dump(@$node->prefix);
}
// the element still answers its own
var_dump($data->documentElement->prefix, $page->documentElement->localName);
?>
--EXPECT--
NULL
NULL
NULL
NULL
NULL
string(4) "html"
