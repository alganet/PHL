--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
header() refuses a line break or a NUL inside the header, in the CLI too
--FILE--
<?php
ob_start();
$r = [];
foreach (["X-Foo1: a\nb", "X-Foo2: a\r\nb", "X-Foo3: a\rb", "X-Foo4: a\0b", "X-Foo5: ok\n", "X-Foo6: ok\r\n", "X-Foo7:\n", "X-Foo8: a\n b", "\nX-Foo9: a", "X-Foo10: \0", "X-Foo11: a\n\tb", "X-Foo12:  sp  ", "X-Foo13: a\r"] as $h) {
    @header($h); $r[] = json_encode($h) . ' ' . json_encode(error_get_last()['message'] ?? null); error_clear_last();
}
$r[] = json_encode(headers_list());
ob_end_clean();
echo implode("\n", $r), "\n";
--EXPECT--
"X-Foo1: a\nb" "Header may not contain more than a single header, new line detected"
"X-Foo2: a\r\nb" "Header may not contain more than a single header, new line detected"
"X-Foo3: a\rb" "Header may not contain more than a single header, new line detected"
"X-Foo4: a\u0000b" "Header may not contain NUL bytes"
"X-Foo5: ok\n" null
"X-Foo6: ok\r\n" null
"X-Foo7:\n" null
"X-Foo8: a\n b" "Header may not contain more than a single header, new line detected"
"\nX-Foo9: a" "Header may not contain more than a single header, new line detected"
"X-Foo10: \u0000" "Header may not contain NUL bytes"
"X-Foo11: a\n\tb" "Header may not contain more than a single header, new line detected"
"X-Foo12:  sp  " null
"X-Foo13: a\r" null
[]
