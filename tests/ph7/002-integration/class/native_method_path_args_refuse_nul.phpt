--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Native methods that read a path refuse a NUL byte
--FILE--
<?php
// The native methods php reads with Z_PARAM_PATH refuse a NUL byte before
// they act -- asXML() included, which would otherwise write a file named
// after the part before the NUL.
$doc = new DOMDocument;
$doc->loadXML('<root a="1"><x/></root>');
$xpath = new DOMXPath($doc);
$modern = Dom\XMLDocument::createFromString('<root/>');
$html = Dom\HTMLDocument::createEmpty();
$calls = [
    'createAttribute' => fn() => $doc->createAttribute("id\0x"),
    'getElementsByTagName' => fn() => $doc->getElementsByTagName("x\0"),
    'getElementsByTagNameNS' => fn() => $doc->documentElement->getElementsByTagNameNS('urn:a', "x\0"),
    'DOMXPath::quote' => fn() => DOMXPath::quote("it\0s"),
    'registerPhpFunctionNS' => fn() => $xpath->registerPhpFunctionNS("urn:\0", 'f', 'strlen'),
    'Dom getElementsByClassName' => fn() => $html->createElement('p')->getElementsByClassName("c\0"),
    'Dom createHTMLDocument' => fn() => (new Dom\Implementation)->createHTMLDocument("t\0"),
    'Dom TokenList::toggle' => fn() => $html->createElement('p')->classList->toggle("c\0"),
    'DateTimeZone' => fn() => new DateTimeZone("UTC\0"),
    'SimpleXMLElement::asXML' => fn() => simplexml_load_string('<r/>')->asXML(sys_get_temp_dir() . "/phl_nul_\0.xml"),
    'SQLite3::openBlob' => fn() => (new SQLite3(':memory:'))->openBlob('t', 'c', 1, "main\0"),
    'Phar::isValidPharFilename' => fn() => Phar::isValidPharFilename("app\0.phar"),
];
foreach ($calls as $label => $f) {
    try {
        $f();
        echo "$label: accepted\n";
    } catch (ValueError $e) {
        echo $e->getMessage(), "\n";
    }
}
$truncated = sys_get_temp_dir() . '/phl_nul_';
var_dump(file_exists($truncated));
@unlink($truncated);
--EXPECT--
DOMDocument::createAttribute(): Argument #1 ($localName) must not contain any null bytes
DOMDocument::getElementsByTagName(): Argument #1 ($qualifiedName) must not contain any null bytes
DOMElement::getElementsByTagNameNS(): Argument #2 ($localName) must not contain any null bytes
DOMXPath::quote(): Argument #1 ($str) must not contain any null bytes
DOMXPath::registerPhpFunctionNS(): Argument #1 ($namespaceURI) must not contain any null bytes
Dom\Element::getElementsByClassName(): Argument #1 ($classNames) must not contain any null bytes
Dom\Implementation::createHTMLDocument(): Argument #1 ($title) must not contain any null bytes
Dom\TokenList::toggle(): Argument #1 ($token) must not contain any null bytes
DateTimeZone::__construct(): Argument #1 ($timezone) must not contain any null bytes
SimpleXMLElement::asXML(): Argument #1 ($filename) must not contain any null bytes
SQLite3::openBlob(): Argument #4 ($database) must not contain any null bytes
Phar::isValidPharFilename(): Argument #1 ($filename) must not contain any null bytes
bool(false)
