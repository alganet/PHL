--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An unparsed entity declared without a notation name answers notationName ""
--FILE--
<?php
$xml = <<<XML
<!DOCTYPE r [
  <!ENTITY parsed "value">
  <!ENTITY ext SYSTEM "e">
  <!NOTATION n SYSTEM "s">
  <!ENTITY named SYSTEM "u" NDATA n>
  <!ENTITY unnamed SYSTEM "u" NDATA >
  <!ENTITY unnamedPublic PUBLIC "pub" "u" NDATA >
]>
<r/>
XML;
$d = new DOMDocument;
$d->loadXML($xml);
$m = Dom\XMLDocument::createFromString($xml);
foreach (['parsed', 'ext', 'named', 'unnamed', 'unnamedPublic'] as $name) {
  foreach (['legacy' => $d, 'modern' => $m] as $fam => $doc) {
    $e = $doc->doctype->entities->getNamedItem($name);
    echo "$fam $name: ", var_export($e?->notationName, true), " ", var_export($e?->publicId, true), " ", var_export($e?->systemId, true), "\n";
  }
}
--EXPECT--
legacy parsed: NULL NULL NULL
modern parsed: NULL NULL NULL
legacy ext: NULL NULL NULL
modern ext: NULL NULL NULL
legacy named: 'n' NULL 'u'
modern named: 'n' NULL 'u'
legacy unnamed: '' NULL 'u'
modern unnamed: '' NULL 'u'
legacy unnamedPublic: '' 'pub' 'u'
modern unnamedPublic: '' 'pub' 'u'
