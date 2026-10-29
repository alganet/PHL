--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A catch header's own syntax error before an attribute group in it is php's answer, not the group
--FILE--
<?php
foreach ([
    'try { } catch ( E F $e #[A] ) { }',
    'try { } catch ( E 1 $e #[A] ) { }',
    'try { } catch ( E | $e #[A] ) { }',
    'try { } catch ( E $e $f #[A] ) { }',
    'try { } catch ( \A\B | C $e #[A] ) { }',
    'try { } catch ( E $e ) #[A] { }',
] as $src) {
    try {
        eval($src);
    } catch (ParseError $e) {
        echo json_encode($src), ": ", $e->getMessage(), "\n";
    }
}
?>
--EXPECT--
"try { } catch ( E F $e #[A] ) { }": syntax error, unexpected identifier "F", expecting ")"
"try { } catch ( E 1 $e #[A] ) { }": syntax error, unexpected integer "1", expecting ")"
"try { } catch ( E | $e #[A] ) { }": syntax error, unexpected variable "$e"
"try { } catch ( E $e $f #[A] ) { }": syntax error, unexpected variable "$f", expecting ")"
"try { } catch ( \\A\\B | C $e #[A] ) { }": syntax error, unexpected token "#[", expecting ")"
"try { } catch ( E $e ) #[A] { }": syntax error, unexpected token "#[", expecting "{"
