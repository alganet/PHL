--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
FILTER_VALIDATE_INT reads the base before the sign, takes 0o, and reads hex and octal unsigned
--FILE--
<?php
$hex = ['flags' => FILTER_FLAG_ALLOW_HEX];
$oct = ['flags' => FILTER_FLAG_ALLOW_OCTAL];
$cases = [
    // A leading zero picks the base before any sign is read, so a sign is
    // decimal-only.
    ['0x2a', $hex], ['-0x2a', $hex], ['+0x2a', $hex],
    ['052', $oct], ['-052', $oct], ['+052', $oct],
    // The explicit octal prefix.
    ['0o52', $oct], ['0O52', $oct], ['0o', $oct], ['0o9', $oct], ['0o52', $hex],
    // Hex and octal are read as unsigned 64 bits.
    ['0xffffffffffffffff', $hex], ['0x8000000000000000', $hex], ['0x10000000000000000', $hex],
    ['01777777777777777777777', $oct], ['02000000000000000000000', $oct],
    // Zero, signed zero, and leading zeros in decimal.
    ['0', 0], ['00', 0], ['-0', 0], ['+0', 0], ['-00', 0], ['00', $oct],
    ['-9223372036854775808', 0], ['9223372036854775808', 0],
];
foreach ($cases as [$in, $opts]) {
    printf("%-26s %-6s %s\n", $in, $opts ? ($opts['flags'] === FILTER_FLAG_ALLOW_HEX ? 'hex' : 'octal') : '-',
        var_export(filter_var($in, FILTER_VALIDATE_INT, $opts), true));
}
--EXPECT--
0x2a                       hex    42
-0x2a                      hex    false
+0x2a                      hex    false
052                        octal  42
-052                       octal  false
+052                       octal  false
0o52                       octal  42
0O52                       octal  42
0o                         octal  false
0o9                        octal  false
0o52                       hex    false
0xffffffffffffffff         hex    -1
0x8000000000000000         hex    -9223372036854775807-1
0x10000000000000000        hex    false
01777777777777777777777    octal  -1
02000000000000000000000    octal  false
0                          -      0
00                         -      false
-0                         -      0
+0                         -      0
-00                        -      false
00                         octal  0
-9223372036854775808       -      -9223372036854775807-1
9223372036854775808        -      false
