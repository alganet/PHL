--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\Node: a write to a lazily-filled slot (children, classList, implementation) is refused under the object's class, before and after the slot is filled
--SKIPIF--
<?php
if (!class_exists('Dom\XMLDocument')) {
    die("skip this build has no Dom\\XMLDocument\n");
}
--FILE--
<?php
$x = Dom\XMLDocument::createFromString('<r class="a"><c/></r>');
$h = Dom\HTMLDocument::createFromString('<!DOCTYPE html><p class="z">x</p>', LIBXML_NOERROR);
$t = [[$x,'children'], [$x,'implementation'], [$x->documentElement,'children'], [$x->documentElement,'classList'],
      [$h,'children'], [$h,'implementation'], [$h->body->firstChild,'classList'], [$h->body,'children'],
      [$x->createDocumentFragment(),'children']];
foreach ([false, true] as $readFirst) {
  echo $readFirst ? "after a read:\n" : "first access is the write:\n";
  foreach ($t as [$o, $n]) {
    if ($readFirst) { $o->$n; }
    try { $o->$n = null; echo get_class($o), "::$n written\n"; } catch (Throwable $e) { echo "  ", get_class($e), ": ", $e->getMessage(), "\n"; }
  }
}
--EXPECT--
first access is the write:
  Error: Cannot modify readonly property Dom\XMLDocument::$children
  Error: Cannot modify readonly property Dom\XMLDocument::$implementation
  Error: Cannot modify readonly property Dom\Element::$children
  Error: Cannot modify readonly property Dom\Element::$classList
  Error: Cannot modify readonly property Dom\HTMLDocument::$children
  Error: Cannot modify readonly property Dom\HTMLDocument::$implementation
  Error: Cannot modify readonly property Dom\HTMLElement::$classList
  Error: Cannot modify readonly property Dom\HTMLElement::$children
  Error: Cannot modify readonly property Dom\DocumentFragment::$children
after a read:
  Error: Cannot modify readonly property Dom\XMLDocument::$children
  Error: Cannot modify readonly property Dom\XMLDocument::$implementation
  Error: Cannot modify readonly property Dom\Element::$children
  Error: Cannot modify readonly property Dom\Element::$classList
  Error: Cannot modify readonly property Dom\HTMLDocument::$children
  Error: Cannot modify readonly property Dom\HTMLDocument::$implementation
  Error: Cannot modify readonly property Dom\HTMLElement::$classList
  Error: Cannot modify readonly property Dom\HTMLElement::$children
  Error: Cannot modify readonly property Dom\DocumentFragment::$children
