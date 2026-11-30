--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMDocument::schemaValidate() and relaxNGValidate() refuse a schema path spelling %00
--DESCRIPTION--
libxml opens a schema file itself and, when the name as written does not
open, retries it URI-unescaped -- so `x%00z` would read a file named `x`.
php's opener refuses a percent-encoded NUL: it warns, and libxml reports
the load it could not make. A file named `x` beside it is never read; an
ordinary schema still validates.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-schema-nul-' . getmypid();
@mkdir($dir);
chdir($dir);
$real = realpath($dir);
$xsd = '<xs:schema xmlns:xs="http://www.w3.org/2001/XMLSchema"><xs:element name="r"/></xs:schema>';
$rng = '<element name="r" xmlns="http://relaxng.org/ns/structure/1.0"><empty/></element>';
file_put_contents("$dir/x", $xsd);
file_put_contents("$dir/y", $rng);
file_put_contents("$dir/ok.xsd", $xsd);
set_error_handler(function ($no, $str) use ($dir, $real) {
    // libxml 2.13 reworded its loader's warning ("failed to load external entity
    // \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
    $str = preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $str);
    // (on Windows php names the resolved path with its backslashes)
    echo "  warning: ", str_replace('\\', '/', str_replace([$real, $dir], 'DIR', $str)), "\n";
    return true;
});
$d = new DOMDocument;
$d->loadXML('<r/>');
echo "schema x%00z: ", var_export($d->schemaValidate('x%00z'), true), "\n";
echo "rng y%00z: ", var_export($d->relaxNGValidate('y%00z'), true), "\n";
echo "schema ok.xsd: ", var_export($d->schemaValidate('ok.xsd'), true), "\n";
echo "rng y: ", var_export($d->relaxNGValidate('y'), true), "\n";
restore_error_handler();
foreach (['x', 'y', 'ok.xsd'] as $f) {
    unlink("$dir/$f");
}
chdir(sys_get_temp_dir());
rmdir($dir);

--EXPECT--
schema x%00z:   warning: DOMDocument::schemaValidate(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::schemaValidate(): I/O warning : failed to load "DIR/x%00z"
  warning: DOMDocument::schemaValidate(): Failed to locate the main schema resource at 'DIR/x%00z'.
  warning: DOMDocument::schemaValidate(): Invalid Schema
false
rng y%00z:   warning: DOMDocument::relaxNGValidate(): URI must not contain percent-encoded NUL bytes
  warning: DOMDocument::relaxNGValidate(): I/O warning : failed to load "DIR/y%00z"
  warning: DOMDocument::relaxNGValidate(): xmlRelaxNGParse: could not load DIR/y%00z
  warning: DOMDocument::relaxNGValidate(): Invalid RelaxNG
false
schema ok.xsd: true
rng y: true
