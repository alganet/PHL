--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_decode reads true, false and null in lower case only
--FILE--
<?php
// JSON's three literals are lower-case only: any other spelling of true, false
// or null is a syntax error, at the top level and inside a container alike.
foreach (['true', 'True', 'TRUE', 'false', 'False', 'null', 'Null', 'NULL', '[true]', '[True]',
          '{"a":null}', '{"a":nULL}', '[false,True]'] as $s) {
    $r = json_decode($s, true);
    echo str_pad($s, 13), json_last_error(), ' ', var_export($r, true), ' ',
        json_validate($s) ? 'valid' : 'invalid', "\n";
}
--EXPECT--
true         0 true valid
True         4 NULL invalid
TRUE         4 NULL invalid
false        0 false valid
False        4 NULL invalid
null         0 NULL valid
Null         4 NULL invalid
NULL         4 NULL invalid
[true]       0 array (
  0 => true,
) valid
[True]       4 NULL invalid
{"a":null}   0 array (
  'a' => NULL,
) valid
{"a":nULL}   4 NULL invalid
[false,True] 4 NULL invalid
