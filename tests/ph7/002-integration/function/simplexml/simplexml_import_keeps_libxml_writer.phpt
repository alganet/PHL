--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
ext/dom: a tree Dom\import_simplexml() brought in keeps libxml's writer
--FILE--
<?php
/* php keeps a document's WRITER apart from its class tree: only php 8.4's own
 * producers install that tree's serializer. A tree SimpleXML parsed and
 * Dom\import_simplexml() handed out is a Dom\XMLDocument that still writes
 * libxml's way -- a trailing newline, and none of the bindings the namespaced
 * factory invents (php keeps those in a per-document map libxml never sees) --
 * and its encoding names read the raw encoding, null when nothing declared one. */
function enc(string $l, $d): void {
    echo "$l:";
    foreach (['charset', 'characterSet', 'inputEncoding'] as $p) { echo ' ', $p, '=', var_export($d->$p, true); }
    if ($d instanceof Dom\XMLDocument) { echo ' xmlEncoding=', var_export($d->xmlEncoding, true); }
    echo "\n";
}
echo "-- the producers always set an encoding\n";
enc('createFromString', Dom\XMLDocument::createFromString('<a/>'));
enc('declared', Dom\XMLDocument::createFromString('<?xml version="1.0" encoding="ISO-8859-1"?><a/>'));
enc('createEmpty', Dom\XMLDocument::createEmpty());
enc('createEmpty latin', Dom\XMLDocument::createEmpty('1.0', 'ISO-8859-1'));
enc('implementation', (new Dom\Implementation)->createDocument(null, 'a'));
enc('html', Dom\HTMLDocument::createEmpty());

echo "-- a tree SimpleXML made\n";
$sx = simplexml_load_string('<a xmlns:p="urn:p"><b/></a>');
$e = Dom\import_simplexml($sx);
$d = $e->ownerDocument;
enc('imported', $d);
$e->appendChild($d->createElementNS('urn:z', 'z:k'));
$y = $d->createElementNS('urn:y', 'y:k');
$y->setAttributeNS('urn:w', 'w:at', '1');
$e->firstChild->appendChild($y);
var_dump($d->saveXml());
var_dump($d->saveXml($e));
var_dump($d->saveXml($e->firstChild));
var_dump($d->saveXml($d));
var_dump($d->saveXml(null, LIBXML_NOEMPTYTAG));
$d->formatOutput = true;
var_dump($d->saveXml());
$d->formatOutput = false;
$f = tempnam(sys_get_temp_dir(), 'phl');
var_dump($d->saveXmlFile($f), file_get_contents($f));
unlink($f);
echo "-- SimpleXML's own dump is the same writer\n";
var_dump($sx->asXML());
var_dump($sx->b->asXML());
echo "-- a copy writes the way its source does\n";
$c = clone $d;
var_dump(get_class($c), $c->saveXml(), $c->charset);
var_dump($d->cloneNode(true)->saveXml());
echo "-- innerHTML is php 8.4's serializer on any tree\n";
var_dump($e->innerHTML);
echo "-- an encoding set later is read and declared\n";
$d->charset = 'UTF-8';
enc('after set', $d);
var_dump($d->saveXml());
echo "-- a tree php 8.4 made keeps its own writer, copies too\n";
$m = Dom\XMLDocument::createFromString('<a/>');
$m->documentElement->appendChild($m->createElementNS('urn:z', 'z:k'));
var_dump($m->saveXml(), (clone $m)->saveXml(), $m->cloneNode(true)->saveXml());
var_dump(simplexml_import_dom($m)->asXML());
--EXPECT--
-- the producers always set an encoding
createFromString: charset='UTF-8' characterSet='UTF-8' inputEncoding='UTF-8' xmlEncoding='UTF-8'
declared: charset='ISO-8859-1' characterSet='ISO-8859-1' inputEncoding='ISO-8859-1' xmlEncoding='ISO-8859-1'
createEmpty: charset='UTF-8' characterSet='UTF-8' inputEncoding='UTF-8' xmlEncoding='UTF-8'
createEmpty latin: charset='ISO-8859-1' characterSet='ISO-8859-1' inputEncoding='ISO-8859-1' xmlEncoding='ISO-8859-1'
implementation: charset='UTF-8' characterSet='UTF-8' inputEncoding='UTF-8' xmlEncoding='UTF-8'
html: charset='UTF-8' characterSet='UTF-8' inputEncoding='UTF-8'
-- a tree SimpleXML made
imported: charset=NULL characterSet=NULL inputEncoding=NULL xmlEncoding=NULL
string(74) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
string(51) "<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>"
string(22) "<b><y:k w:at="1"/></b>"
string(91) "<?xml version="1.0" encoding="UTF-8"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
string(84) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"></y:k></b><z:k></z:k></a>
"
string(89) "<?xml version="1.0"?>
<a xmlns:p="urn:p">
  <b>
    <y:k w:at="1"/>
  </b>
  <z:k/>
</a>
"
int(74)
string(74) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
-- SimpleXML's own dump is the same writer
string(74) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
string(22) "<b><y:k w:at="1"/></b>"
-- a copy writes the way its source does
string(15) "Dom\XMLDocument"
string(74) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
NULL
string(74) "<?xml version="1.0"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
-- innerHTML is php 8.4's serializer on any tree
string(76) "<b><y:k xmlns:y="urn:y" xmlns:w="urn:w" w:at="1"/></b><z:k xmlns:z="urn:z"/>"
-- an encoding set later is read and declared
after set: charset='UTF-8' characterSet='UTF-8' inputEncoding='UTF-8' xmlEncoding='UTF-8'
string(91) "<?xml version="1.0" encoding="UTF-8"?>
<a xmlns:p="urn:p"><b><y:k w:at="1"/></b><z:k/></a>
"
-- a tree php 8.4 made keeps its own writer, copies too
string(68) "<?xml version="1.0" encoding="UTF-8"?>
<a><z:k xmlns:z="urn:z"/></a>"
string(68) "<?xml version="1.0" encoding="UTF-8"?>
<a><z:k xmlns:z="urn:z"/></a>"
string(68) "<?xml version="1.0" encoding="UTF-8"?>
<a><z:k xmlns:z="urn:z"/></a>"
string(68) "<?xml version="1.0" encoding="UTF-8"?>
<a><z:k xmlns:z="urn:z"/></a>"
