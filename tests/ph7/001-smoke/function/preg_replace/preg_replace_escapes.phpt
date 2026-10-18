--CREDITS--
SPDX-FileCopyrightText: 2025 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
preg_replace replacement escapes and two-digit references
--FILE--
<?php
// A backslash before `\` or `$` is consumed; the reference number takes
// two digits whether or not the pattern has that many groups.
foreach (['\\$1', '\\$', '\\\\1', '\\\\$1', '$1\\', '\\x', '${1}x', '\\${1}',
          '$$1', '\\\\\\$1', '$12', '${12}', '\\12', '\\0', '$0', '${123}', "\$\0" . '1', '$'] as $rep) {
    echo json_encode($rep), ' => ', json_encode(preg_replace('/(a)(b)?/', $rep, 'zaz')), "\n";
}
// The testdox shape: a dollar amount in the replacement is a reference.
echo preg_replace('/x/', 'The "\\$12.34" is used', 'x'), "\n";
echo preg_replace('/(\d)/', '[$1$11]', 'a1b'), "\n";
--EXPECT--
"\\$1" => "z$1z"
"\\$" => "z$z"
"\\\\1" => "z\\1z"
"\\\\$1" => "z\\az"
"$1\\" => "za\\z"
"\\x" => "z\\xz"
"${1}x" => "zaxz"
"\\${1}" => "z${1}z"
"$$1" => "z$az"
"\\\\\\$1" => "z\\$1z"
"$12" => "zz"
"${12}" => "zz"
"\\12" => "zz"
"\\0" => "zaz"
"$0" => "zaz"
"${123}" => "z${123}z"
"$\u00001" => "z$\u00001z"
"$" => "z$z"
The "$12.34" is used
a[1]b
