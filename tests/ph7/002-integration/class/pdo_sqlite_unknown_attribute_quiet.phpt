--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
PDO sqlite: an attribute the driver does not take is a quiet false to setAttribute()
--EXTENSIONS--
pdo_sqlite
--INI--
display_errors=1
log_errors=0
html_errors=0
--FILE--
<?php
$db = new PDO('sqlite::memory:');
$unknown = [PDO::ATTR_EMULATE_PREPARES, PDO::ATTR_PREFETCH, PDO::ATTR_AUTOCOMMIT, PDO::ATTR_CURSOR, 4242];
foreach ([PDO::ERRMODE_SILENT, PDO::ERRMODE_WARNING, PDO::ERRMODE_EXCEPTION] as $mode) {
    $db->setAttribute(PDO::ATTR_ERRMODE, $mode);
    $answers = [];
    foreach ($unknown as $attr) {
        $answers[] = var_export($db->setAttribute($attr, 1), true);
    }
    echo "mode $mode: ", implode(' ', $answers), ' ', $db->errorCode(), "\n";
}

// getAttribute() of one is reported by the error mode, and answers false
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_SILENT);
var_dump($db->getAttribute(PDO::ATTR_PREFETCH), $db->errorCode());
$db->setAttribute(PDO::ATTR_ERRMODE, PDO::ERRMODE_WARNING);
var_dump($db->getAttribute(4242));
?>
--EXPECTF--
mode 0: false false false false false 00000
mode 1: false false false false false 00000
mode 2: false false false false false 00000

Warning: PDO::getAttribute(): SQLSTATE[IM001]: Driver does not support this function: driver does not support that attribute in %s on line 15
bool(false)
string(5) "IM001"

Warning: PDO::getAttribute(): SQLSTATE[IM001]: Driver does not support this function: driver does not support that attribute in %s on line 17
bool(false)
