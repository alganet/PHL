--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A DOM load names a missing Windows drive path the way php's virtual_file_ex() writes it
--DESCRIPTION--
On Windows a local file uri's path is resolved lexically with the drive letter
in capitals (`file:///c:/q/../m.xml` is C:\m.xml), while a bare drive path is
handed over as written: `C:` parses as a URI scheme in dom_get_valid_file_path().
Expectations taken from php.exe on Windows; the handler folds libxml's own
rendering (its wording, a `file:/` prefix, the slash direction).
--SKIPIF--
<?php if (PHP_OS_FAMILY !== 'Windows') die('skip Windows drive paths'); ?>
--FILE--
<?php
set_error_handler(function ($no, $str) {
    $str = str_replace('\\', '/', $str);
    echo preg_replace('/failed to load (?:external entity )?"(?:file:\/)?([^"]*)"(?:: No such file or directory)?/', 'failed to load [$1]', $str), "\n";
    return true;
});
foreach (['file:///c:/q/../m.xml', 'file://localhost/d:/x/./m.xml', 'C:/x/../y/m.xml', 'c:\x\.\y\m.xml'] as $p) {
    $d = new DOMDocument;
    echo $p, ' ', var_export($d->load($p), true), "\n";
}
?>
--EXPECT--
file:///c:/q/../m.xml DOMDocument::load(): I/O warning : failed to load [C:/m.xml]
false
file://localhost/d:/x/./m.xml DOMDocument::load(): I/O warning : failed to load [D:/x/m.xml]
false
C:/x/../y/m.xml DOMDocument::load(): I/O warning : failed to load [C:/x/../y/m.xml]
false
c:\x\.\y\m.xml DOMDocument::load(): I/O warning : failed to load [c:/x/./y/m.xml]
false
