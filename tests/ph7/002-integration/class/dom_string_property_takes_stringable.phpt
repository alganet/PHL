--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM string property takes a Stringable object through its __toString()
--EXTENSIONS--
dom
--FILE--
<?php
class Label {
    function __construct(private string $text) {}
    function __toString(): string { return $this->text; }
}
class Broken {
    function __toString(): string { throw new RuntimeException('no text'); }
}
class Plain {}

$doc = new DOMDocument();
$doc->loadXML('<note kind="memo">hello</note>');
$note = $doc->documentElement;

$doc->version = new Label('1.1');
$note->nodeValue = new Label('bye');
$note->getAttributeNode('kind')->value = new Label('todo');
var_dump($doc->version, $note->textContent, $note->getAttribute('kind'));

// a throwing __toString() leaves the property alone
try {
    $doc->version = new Broken;
} catch (RuntimeException $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
try {
    $note->textContent = new Broken;
} catch (RuntimeException $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
var_dump($doc->version, $note->textContent);

// an object with no __toString() is still refused
try {
    $doc->version = new Plain;
} catch (TypeError $e) {
    echo get_class($e), ': ', $e->getMessage(), "\n";
}
echo $doc->saveXML();
?>
--EXPECT--
string(3) "1.1"
string(3) "bye"
string(4) "todo"
RuntimeException: no text
RuntimeException: no text
string(3) "1.1"
string(3) "bye"
TypeError: Cannot assign Plain to property DOMDocument::$version of type ?string
<?xml version="1.1"?>
<note kind="todo">bye</note>
