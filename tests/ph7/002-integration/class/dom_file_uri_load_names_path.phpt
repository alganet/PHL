--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMDocument::load() names a local file URI by the path it carries
--EXTENSIONS--
dom
--FILE--
<?php
$file = __DIR__ . '/dom_file_uri_load_names_path.xml';
file_put_contents($file, '<r/>');

$doc = new DOMDocument();
var_dump($doc->load('file://' . $file));
echo str_replace(__DIR__, 'DIR', $doc->documentURI), "\n";
var_dump($doc->load('file://localhost' . $file));
echo str_replace(__DIR__, 'DIR', $doc->documentURI), "\n";

libxml_use_internal_errors(true);
var_dump($doc->load('file:///nonexistent-dir/missing.xml'));
echo trim(libxml_get_last_error()->message), "\n";
?>
--CLEAN--
<?php @unlink(__DIR__ . "/dom_file_uri_load_names_path.xml"); ?>
--EXPECT--
bool(true)
DIR/dom_file_uri_load_names_path.xml
bool(true)
DIR/dom_file_uri_load_names_path.xml
bool(false)
failed to load external entity "/nonexistent-dir/missing.xml"
