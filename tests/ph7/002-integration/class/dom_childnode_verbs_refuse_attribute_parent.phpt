--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
before(), after() and replaceWith() refuse a parent that cannot hold children first
--EXTENSIONS--
dom
--FILE--
<?php
$doc = new DOMDocument();
$label = $doc->createElement('label');
$attr = $doc->createAttribute('title');
$label->setAttributeNode($attr);
$text = $doc->createTextNode('hello');
$attr->appendChild($text);

$foreign = new DOMComment('from nowhere');
$local = $doc->createComment('from here');
foreach (['before', 'after', 'replaceWith'] as $verb) {
    foreach (['foreign' => $foreign, 'local' => $local, 'string' => 'plain'] as $kind => $arg) {
        try {
            $text->$verb($arg);
            echo "$verb($kind): inserted\n";
        } catch (DOMException $e) {
            echo "$verb($kind): ", $e->getMessage(), "\n";
        }
    }
}
var_dump($attr->value, $foreign->ownerDocument === null);

// an element parent still takes them
$label->appendChild($inner = $doc->createTextNode('x'));
$inner->before($local);
echo $doc->saveXML($label), "\n";
?>
--EXPECT--
before(foreign): Hierarchy Request Error
before(local): Hierarchy Request Error
before(string): Hierarchy Request Error
after(foreign): Hierarchy Request Error
after(local): Hierarchy Request Error
after(string): Hierarchy Request Error
replaceWith(foreign): Hierarchy Request Error
replaceWith(local): Hierarchy Request Error
replaceWith(string): Hierarchy Request Error
string(5) "hello"
bool(true)
<label title="hello"><!--from here-->x</label>
