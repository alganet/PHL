--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Iterating a DTD entity or notation map keys each entry by its name
--FILE--
<?php
// an entity's struct is not an element's: its key must not be read through a namespace
foreach (['short' => 'a', 'long' => str_repeat('original content ', 8)] as $label => $content) {
  $dom = Dom\XMLDocument::createFromString("<!DOCTYPE root [<!ENTITY ent \"$content\"><!NOTATION n SYSTEM \"x\">]><root/>");
  foreach ([$dom->doctype->entities, $dom->doctype->notations] as $map) {
    foreach ($map as $k => $v) { echo "$label: "; var_dump($k, $v->nodeName); }
  }
  $legacy = new DOMDocument; $legacy->loadXML("<!DOCTYPE root [<!ENTITY ent \"$content\"><!NOTATION n SYSTEM \"x\">]><root/>");
  foreach ([$legacy->doctype->entities, $legacy->doctype->notations] as $map) {
    foreach ($map as $k => $v) { echo "legacy $label: "; var_dump($k, $v->nodeName); }
  }
}
--EXPECT--
short: string(3) "ent"
string(3) "ent"
short: string(1) "n"
string(1) "n"
legacy short: string(3) "ent"
string(3) "ent"
legacy short: string(1) "n"
string(1) "n"
long: string(3) "ent"
string(3) "ent"
long: string(1) "n"
string(1) "n"
legacy long: string(3) "ent"
string(3) "ent"
legacy long: string(1) "n"
string(1) "n"
