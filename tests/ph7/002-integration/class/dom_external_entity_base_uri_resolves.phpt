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
  foreach (['un', 'ext', 'abs', 'p'] as $n) {
    $e = $d->doctype->entities->getNamedItem($n);
    $v = str_replace($cwd, 'CWD', var_export($e->baseURI, true));
    // a legacy INTERNAL entity has no base on libxml 2.9 and the document's on
    // 2.13+; php answers per its build
    if ($fam === 'legacy' && $n === 'p' && in_array($v, ['NULL', "'CWD/'"], true)) { $v = 'NULL or the document base, per libxml'; }
    echo "$fam $n: $v\n";
  }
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
legacy p: NULL or the document base, per libxml
legacy doc: 'CWD/'
