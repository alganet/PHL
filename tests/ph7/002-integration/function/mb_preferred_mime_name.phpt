--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
mb_preferred_mime_name() answers an encoding's MIME name
--SKIPIF--
<?php if (!function_exists('mb_strlen')) die('skip mbstring'); ?>
--FILE--
<?php
// The MIME charset name of an encoding, by its name or any alias: ASCII is
// US-ASCII and SJIS Shift_JIS; a name no encoding has is a ValueError.
foreach (['UTF-8', 'utf8', '8bit', 'ISO-8859-1', 'latin1', 'ASCII', 'us-ascii', 'Windows-1252', 'cp1252', 'EUC-JP', 'SJIS', 'sjis', 'UCS-2', 'UCS-2BE', 'UCS-2LE', 'nope', ''] as $e) {
    try { echo json_encode($e), ' => ', var_export(mb_preferred_mime_name($e), true), "\n"; } catch (Throwable $t) { echo json_encode($e), ' ', get_class($t), ': ', $t->getMessage(), "\n"; }
}
echo new ReflectionFunction('mb_preferred_mime_name');
--EXPECT--
"UTF-8" => 'UTF-8'
"utf8" => 'UTF-8'
"8bit" => '8bit'
"ISO-8859-1" => 'ISO-8859-1'
"latin1" => 'ISO-8859-1'
"ASCII" => 'US-ASCII'
"us-ascii" => 'US-ASCII'
"Windows-1252" => 'Windows-1252'
"cp1252" => 'Windows-1252'
"EUC-JP" => 'EUC-JP'
"SJIS" => 'Shift_JIS'
"sjis" => 'Shift_JIS'
"UCS-2" => 'UCS-2'
"UCS-2BE" => 'UCS-2BE'
"UCS-2LE" => 'UCS-2LE'
"nope" => "nope" ValueError: mb_preferred_mime_name(): Argument #1 ($encoding) must be a valid encoding, "nope" given
"" => "" ValueError: mb_preferred_mime_name(): Argument #1 ($encoding) must be a valid encoding, "" given
Function [ <internal:mbstring> function mb_preferred_mime_name ] {

  - Parameters [1] {
    Parameter #0 [ <required> string $encoding ]
  }
  - Return [ string|false ]
}
