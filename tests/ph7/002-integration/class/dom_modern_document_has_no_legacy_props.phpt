--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
php 8.4's documents have none of DOMDocument's own properties
--DESCRIPTION--
encoding, actualEncoding, version, standalone, config and the parser
directives (preserveWhiteSpace, validateOnParse, resolveExternals,
substituteEntities, recover, strictErrorChecking) are DOMDocument's. A
Dom\XMLDocument has formatOutput and the xml* trio, a Dom\HTMLDocument
neither: property_exists() and isset() answer false for the rest, and a read
is the undefined-property warning. Here both documents fell through to
DOMDocument's reader and answered them all, raising DOMDocument's own
deprecations on the way.
--INI--
display_errors=1
log_errors=0
--FILE--
<?php
$names = ["doctype","implementation","documentElement","actualEncoding","encoding","xmlEncoding","standalone","xmlStandalone","version","xmlVersion","strictErrorChecking","documentURI","config","formatOutput","validateOnParse","resolveExternals","preserveWhiteSpace","recover","substituteEntities","URL","characterSet","charset","inputEncoding","body","head","title","firstElementChild","childElementCount"];
foreach (['html' => Dom\HTMLDocument::createEmpty(), 'xml' => Dom\XMLDocument::createEmpty()] as $k => $d) {
    $row = [];
    foreach ($names as $n) $row[] = $n . "=" . (property_exists($d, $n) ? 'P' : '-') . (isset($d->$n) ? 'I' : '-');
    echo "$k: ", implode(" ", $row), "\n";
}
// reading one is the undefined-property warning and null
var_dump(Dom\HTMLDocument::createEmpty()->encoding);
var_dump(Dom\XMLDocument::createEmpty()->preserveWhiteSpace);
--EXPECTF--
html: doctype=P- implementation=PI documentElement=P- actualEncoding=-- encoding=-- xmlEncoding=-- standalone=-- xmlStandalone=-- version=-- xmlVersion=-- strictErrorChecking=-- documentURI=PI config=-- formatOutput=-- validateOnParse=-- resolveExternals=-- preserveWhiteSpace=-- recover=-- substituteEntities=-- URL=PI characterSet=PI charset=PI inputEncoding=PI body=P- head=P- title=PI firstElementChild=P- childElementCount=PI
xml: doctype=P- implementation=PI documentElement=P- actualEncoding=-- encoding=-- xmlEncoding=PI standalone=-- xmlStandalone=PI version=-- xmlVersion=PI strictErrorChecking=-- documentURI=PI config=-- formatOutput=PI validateOnParse=-- resolveExternals=-- preserveWhiteSpace=-- recover=-- substituteEntities=-- URL=PI characterSet=PI charset=PI inputEncoding=PI body=P- head=P- title=PI firstElementChild=P- childElementCount=PI

Warning: Undefined property: Dom\HTMLDocument::$encoding in %s on line 9
NULL

Warning: Undefined property: Dom\XMLDocument::$preserveWhiteSpace in %s on line 10
NULL
