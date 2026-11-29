--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOM's file loaders name their document by php's rules: a file:// URI for the modern classes, a stream by itself
--EXTENSIONS--
dom
--FILE--
<?php
$dir = __DIR__ . '/dom_document_uri_naming.d';
@mkdir($dir);
file_put_contents("$dir/a b#1.xml", '<r/>');
// the form, and the two last components (the directory part is the machine's).
// Decoded: libxml 2.9 stores a loaded name escaped (`a%20b%231.xml`,
// `data%3Atext/...`) and 2.13+ keeps it as written; php passes either through.
$name = fn($uri) => (str_starts_with($uri, 'file://') ? 'file:// ' : 'path    ')
    . rawurldecode(implode('/', array_slice(explode('/', str_replace('\\', '/', $uri)), -2)));

foreach (["$dir/a b#1.xml", "file://$dir/a b#1.xml"] as $source) {
    echo $name(Dom\XMLDocument::createFromFile($source)->documentURI), "\n";
    echo $name(Dom\HTMLDocument::createFromFile($source, LIBXML_NOERROR)->documentURI), "\n";
    $legacy = new DOMDocument();
    $legacy->load($source);
    echo $name($legacy->documentURI), "\n";
}

// a stream is named by itself, never as a path under the working directory
$legacy = new DOMDocument();
$legacy->load('data:text/xml,<r/>');
echo rawurldecode($legacy->documentURI), "\n";
// (php puts `file:///` in front on Windows, `file://` elsewhere)
echo preg_replace('~^file:///(?=data:)~', 'file://', rawurldecode(Dom\XMLDocument::createFromFile('data:text/xml,<r/>')->documentURI)), "\n";
echo Dom\HTMLDocument::createFromFile('data:text/html,<p>x</p>', LIBXML_NOERROR)->documentURI, "\n";
?>
--CLEAN--
<?php @unlink(__DIR__ . "/dom_document_uri_naming.d/a b#1.xml"); @rmdir(__DIR__ . "/dom_document_uri_naming.d"); ?>
--EXPECT--
file:// dom_document_uri_naming.d/a b#1.xml
file:// dom_document_uri_naming.d/a b#1.xml
path    dom_document_uri_naming.d/a b#1.xml
file:// dom_document_uri_naming.d/a b#1.xml
file:// dom_document_uri_naming.d/a b#1.xml
path    dom_document_uri_naming.d/a b#1.xml
data:text/xml,<r/>
file://data:text/xml,<r/>
data:text/html,<p>x</p>
