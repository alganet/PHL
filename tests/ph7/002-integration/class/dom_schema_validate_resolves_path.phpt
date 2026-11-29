--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMDocument::schemaValidate() and relaxNGValidate() load a schema by its resolved path
--DESCRIPTION--
php hands libxml the schema's path as dom_get_valid_file_path() resolves it
-- absolute and canonical -- so that is the name a load failure or a parse
diagnostic carries, whatever relative spelling the caller used.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-schema-path-' . getmypid();
@mkdir($dir);
chdir($dir);
$real = realpath($dir);
file_put_contents("$dir/s.xsd", '<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="r"/></xs:schema>');
set_error_handler(function ($no, $str) use ($dir, $real) {
    // libxml 2.13 reworded its loader's warning ("failed to load external entity
    // \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
    $str = preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $str);
    echo "  warning: ", str_replace([$real, $dir, '\\'], ['DIR', 'DIR', '/'], $str), "\n";
    return true;
});
$d = new DOMDocument;
$d->loadXML('<r/>');
foreach (['missing.xsd', './missing.xsd', "$dir/missing.xsd", 's.xsd', './s.xsd'] as $p) {
    echo "schema(", str_replace($dir, 'DIR', $p), "): ", var_export($d->schemaValidate($p), true), "\n";
    echo "rng(", str_replace($dir, 'DIR', $p), "): ", var_export(@$d->relaxNGValidate($p) !== null, true), "\n";
}
restore_error_handler();
unlink("$dir/s.xsd");
chdir(sys_get_temp_dir());
rmdir($dir);

--EXPECT--
schema(missing.xsd):   warning: DOMDocument::schemaValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::schemaValidate(): Failed to locate the main schema resource at 'DIR/missing.xsd'.
  warning: DOMDocument::schemaValidate(): Invalid Schema
false
rng(missing.xsd):   warning: DOMDocument::relaxNGValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: could not load DIR/missing.xsd
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
true
schema(./missing.xsd):   warning: DOMDocument::schemaValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::schemaValidate(): Failed to locate the main schema resource at 'DIR/missing.xsd'.
  warning: DOMDocument::schemaValidate(): Invalid Schema
false
rng(./missing.xsd):   warning: DOMDocument::relaxNGValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: could not load DIR/missing.xsd
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
true
schema(DIR/missing.xsd):   warning: DOMDocument::schemaValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::schemaValidate(): Failed to locate the main schema resource at 'DIR/missing.xsd'.
  warning: DOMDocument::schemaValidate(): Invalid Schema
false
rng(DIR/missing.xsd):   warning: DOMDocument::relaxNGValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: could not load DIR/missing.xsd
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
true
schema(s.xsd): true
rng(s.xsd):   warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: DIR/s.xsd is empty
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
true
schema(./s.xsd): true
rng(./s.xsd):   warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: DIR/s.xsd is empty
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
true
