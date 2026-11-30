--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
DOMDocument names a path that is not there with its . and .. segments resolved
--DESCRIPTION--
php's dom_get_valid_file_path() falls back to expand_filepath() for a path
realpath() cannot answer, which drops empty and `.` segments and lets `..`
take the segment before it: `sub/../m.xml` is named DIR/m.xml in the load
failure, whether or not `sub` exists (on Windows with php's backslashes, which
the handler below folds). The same name reaches a schema load. A name that
parses as a URI with a scheme -- `ab:c/...`, `file:/...` -- is no path at all
and goes to libxml as written; only `file:///` and `file://localhost/` are
taken as the local path they carry.
--FILE--
<?php
$dir = sys_get_temp_dir() . '/phl-lexical-path-' . getmypid();
@mkdir($dir);
chdir($dir);
$real = realpath($dir);
file_put_contents("$dir/f.xml", '<r/>');
set_error_handler(function ($no, $str) use ($dir, $real) {
    // libxml 2.13 reworded its loader's warning ("failed to load external entity
    // \"X\"" became "failed to load \"X\": <reason>"); php prints its own build's
    $str = preg_replace('/failed to load (?:external entity )?("[^"]*")(?:: No such file or directory)?/', 'failed to load $1', $str);
    echo "  warning: ", str_replace('\\', '/', str_replace([$real, $dir], 'DIR', $str)), "\n";
    return true;
});
foreach (['sub/../m.xml', './a/./b/../m.xml', 'a//b/m.xml', 'nope/../f.xml',
         'ab:c/../m.xml', 'a1.x-y:z/./m.xml', '9a:z/../m.xml', 'a+b:z/../m.xml',
         'file:/nowhere/q/../m.xml'] as $p) {
    $d = new DOMDocument;
    echo "load($p): ", var_export($d->load($p), true), "\n";
}
$d = new DOMDocument;
$d->loadXML('<r/>');
echo "schema: ", var_export($d->schemaValidate('sub/../missing.xsd'), true), "\n";
restore_error_handler();
unlink("$dir/f.xml");
chdir(sys_get_temp_dir());
rmdir($dir);

--EXPECT--
load(sub/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "DIR/m.xml"
false
load(./a/./b/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "DIR/a/m.xml"
false
load(a//b/m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "DIR/a/b/m.xml"
false
load(nope/../f.xml): true
load(ab:c/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "ab:c/../m.xml"
false
load(a1.x-y:z/./m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "a1.x-y:z/./m.xml"
false
load(9a:z/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "DIR/m.xml"
false
load(a+b:z/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "DIR/m.xml"
false
load(file:/nowhere/q/../m.xml):   warning: DOMDocument::load(): I/O warning : failed to load "file:/nowhere/q/../m.xml"
false
schema:   warning: DOMDocument::schemaValidate(): I/O warning : failed to load "DIR/missing.xsd"
  warning: DOMDocument::schemaValidate(): Failed to locate the main schema resource at 'DIR/missing.xsd'.
  warning: DOMDocument::schemaValidate(): Invalid Schema
false
