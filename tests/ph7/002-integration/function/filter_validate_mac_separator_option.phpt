--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FILTER_VALIDATE_MAC honours the separator option
--FILE--
<?php
// The "separator" option pins which spelling of a MAC address is accepted.
$macs = ['0a-1b-2c-3d-4e-5f', '0a:1b:2c:3d:4e:5f', '0a1b.2c3d.4e5f'];
foreach ([null, '-', ':', '.', '#'] as $sep) {
    $opts = $sep === null ? [] : ['options' => ['separator' => $sep]];
    echo var_export($sep, true), ":";
    foreach ($macs as $mac) {
        echo " ", var_export(filter_var($mac, FILTER_VALIDATE_MAC, $opts) !== false, true);
    }
    echo "\n";
}
// It must be one byte -- refused before the value is looked at -- and a
// separator that is not a string is ignored.
foreach (['::', '', 7] as $sep) {
    try {
        var_dump(filter_var('not a mac', FILTER_VALIDATE_MAC, ['options' => ['separator' => $sep]]));
    } catch (ValueError $e) {
        echo $e->getMessage(), "\n";
    }
}
--EXPECT--
NULL: true true true
'-': true false false
':': false true false
'.': false false true
'#': false false false
filter_var(): "separator" option must be one character long
filter_var(): "separator" option must be one character long
bool(false)
