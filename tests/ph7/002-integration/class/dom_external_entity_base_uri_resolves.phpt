--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
An external entity of a string-parsed document has its baseURI resolved against the working directory
--SKIPIF--
<?php if (PHP_OS_FAMILY === 'Windows') die('skip the working directory is masked as a /-separated path'); ?>
--FILE--
<?php
$xml = '<!DOCTYPE r [<!NOTATION G SYSTEM "v"><!ENTITY un PUBLIC "-" "pic.gif" NDATA G><!ENTITY ext SYSTEM "sub/ext.xml"><!ENTITY abs SYSTEM "http://example.com/a.xml"><!ENTITY p "parsed">]><r/>';
$cwd = getcwd();
$m = Dom\XMLDocument::createFromString($xml);
$l = new DOMDocument; $l->loadXML($xml);
foreach (['modern' => $m, 'legacy' => $l] as $fam => $d) {
  foreach (['un', 'ext', 'abs', 'p'] as $n) { $e = $d->doctype->entities->getNamedItem($n); echo "$fam $n: ", str_replace($cwd, 'CWD', var_export($e->baseURI, true)), "\n"; }
  echo "$fam doc: ", str_replace($cwd, 'CWD', var_export($d->baseURI ?? $d->documentURI, true)), "\n";
}
--EXPECT--
modern un: 'CWD/pic.gif'
modern ext: 'CWD/sub/ext.xml'
modern abs: 'http://example.com/a.xml'
modern p: 'CWD/'
modern doc: 'CWD/'
legacy un: 'CWD/pic.gif'
legacy ext: 'CWD/sub/ext.xml'
legacy abs: 'http://example.com/a.xml'
legacy p: NULL
legacy doc: 'CWD/'
