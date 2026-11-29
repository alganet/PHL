--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
SimpleXML knows a loaded file by the name the script wrote
--EXTENSIONS--
simplexml
dom
--FILE--
<?php
@mkdir(__DIR__ . '/simplexml_file_name_as_written.d');
file_put_contents(__DIR__ . '/simplexml_file_name_as_written.d/doc.xml', '<r/>');
chdir(__DIR__);

// the document is known by the name the script wrote
$x = simplexml_load_file('simplexml_file_name_as_written.d/../simplexml_file_name_as_written.d/doc.xml');
echo dom_import_simplexml($x)->ownerDocument->documentURI, "\n";
$x = new SimpleXMLElement('simplexml_file_name_as_written.d/doc.xml', 0, true);
echo dom_import_simplexml($x)->ownerDocument->documentURI, "\n";

// and so is a file that is not there
libxml_use_internal_errors(true);
var_dump(simplexml_load_file('no-such-dir/missing.xml'));
// libxml 2.13 reworded its loader's warning ("failed to load external entity
// \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
echo preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', trim(libxml_get_last_error()->message)), "\n";
?>
--CLEAN--
<?php @unlink(__DIR__ . "/simplexml_file_name_as_written.d/doc.xml"); @rmdir(__DIR__ . "/simplexml_file_name_as_written.d"); ?>
--EXPECT--
simplexml_file_name_as_written.d/../simplexml_file_name_as_written.d/doc.xml
simplexml_file_name_as_written.d/doc.xml
bool(false)
failed to load "no-such-dir/missing.xml"
