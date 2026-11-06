--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOM file doors refuse a path too long to resolve before reading anything
--EXTENSIONS--
dom
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$tooLong = str_repeat('d', PHP_MAXPATHLEN + 1);
$absolute = '/' . str_repeat('e', PHP_MAXPATHLEN);

$doc = new DOMDocument();
$doc->loadXML('<kept/>');
var_dump($doc->load($tooLong));
var_dump($doc->load($absolute));
// the failed load leaves the document as it was
echo $doc->saveXML($doc->documentElement), "\n";

var_dump($doc->schemaValidate($tooLong));
var_dump($doc->relaxNGValidate($absolute));
?>
--EXPECTF--
bool(false)
bool(false)
<kept/>

Warning: DOMDocument::schemaValidate(): Invalid Schema file source in %s on line 12
bool(false)

Warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG file source in %s on line 13
bool(false)
