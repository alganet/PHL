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

// Windows: a url carries C:/ with forward slashes, file://localhost/ needs its
// slash before the drive, and file:/// takes the drive along (php strips all
// three bytes there); the name is compared by its path alone, as Windows can
// spell it as libxml's file:/C:/... form or with backslashes
$win = DIRECTORY_SEPARATOR === '\\';
$fwd = strtr($file, '\\', '/');
$show = fn($u) => str_replace(strtr(__DIR__, '\\', '/'), 'DIR', preg_replace('~^file:/+(?=[A-Za-z]:)~', '', strtr($u, '\\', '/')));
$doc = new DOMDocument();
var_dump($doc->load('file://' . $file));
echo $show($doc->documentURI), "\n";
var_dump($doc->load('file://localhost' . ($win ? '/' . $fwd : $file)));
echo $show($doc->documentURI), "\n";

libxml_use_internal_errors(true);
var_dump($doc->load($win ? 'file:///' . substr($fwd, 0, 2) . '/nonexistent-dir/missing.xml' : 'file:///nonexistent-dir/missing.xml'));
// libxml 2.13 reworded its loader's warning ("failed to load external entity
// \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
echo preg_replace(['/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', '~"[A-Za-z]:~'], ['failed to load $1', '"'], strtr(trim(libxml_get_last_error()->message), '\\', '/')), "\n";
?>
--CLEAN--
<?php @unlink(__DIR__ . "/dom_file_uri_load_names_path.xml"); ?>
--EXPECT--
bool(true)
DIR/dom_file_uri_load_names_path.xml
bool(true)
DIR/dom_file_uri_load_names_path.xml
bool(false)
failed to load "/nonexistent-dir/missing.xml"
