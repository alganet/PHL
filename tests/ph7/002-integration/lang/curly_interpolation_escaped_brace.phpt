--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A backslash before { keeps {$ from opening an interpolation
--FILE--
<?php
$v = 'V';
echo " \{$ |", "\n";
echo "\{$v}|\{$v |a\{$ b|\\{$v}|\{ $v|", "\n";
echo "\"{$v}\"|\\\"{$v}|{$v}{$v}\"{$v}\\", "\n";
--EXPECT--
 \{$ |
\{V}|\{V |a\{$ b|\V|\{ V|
"V"|\"V|VV"V\
