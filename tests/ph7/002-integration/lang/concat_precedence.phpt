--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
`.` binds looser than arithmetic and the shifts, and tighter than `|>`
--DESCRIPTION--
php 8 moved the concatenation operator below `+`, `-`, `<<` and `>>`, so
`"a" . 1 + 2` is "a3"; php 8.5's pipe sits below `.`, and both bind tighter
than the comparisons. This engine still gave `.` the precedence of `+`, which
made `"a" . 1 + 2` the TypeError of adding to a string.
--FILE--
<?php
/* php 8 binds `.` LOOSER than `+`, `-`, `<<` and `>>`, and 8.5's `|>` looser
 * still, with both tighter than the comparisons. */
$rows = [
    '"a" . 1 + 2'       => "a" . 1 + 2,
    '"z" . 3 - 1'       => "z" . 3 - 1,
    '1 + 2 . "x"'       => 1 + 2 . "x",
    '"a" . 1 << 2'      => "a" . 1 << 2,
    '8 >> 1 . "y"'      => 8 >> 1 . "y",
    '2 * 3 . 4'         => 2 * 3 . 4,
    '-1 . 2'            => -1 . 2,
    '2 ** 2 . 1'        => 2 ** 2 . 1,
    '"a" . "b" |> strtoupper(...)' => "a" . "b" |> strtoupper(...),
    '"a" . 1 < "a2"'    => "a" . 1 < "a2",
    '"a" . 1 == "a1"'   => "a" . 1 == "a1",
    '1 . 2 + 3 . 4'     => 1 . 2 + 3 . 4,
];
foreach ($rows as $src => $v) {
    echo str_pad($src, 30), var_export($v, true), "\n";
}
?>
--EXPECT--
"a" . 1 + 2                   'a3'
"z" . 3 - 1                   'z2'
1 + 2 . "x"                   '3x'
"a" . 1 << 2                  'a4'
8 >> 1 . "y"                  '4y'
2 * 3 . 4                     '64'
-1 . 2                        '-12'
2 ** 2 . 1                    '41'
"a" . "b" |> strtoupper(...)  'AB'
"a" . 1 < "a2"                true
"a" . 1 == "a1"               true
1 . 2 + 3 . 4                 '154'
