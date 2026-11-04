--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
A pattern using \C fails to compile under the u modifier
--FILE--
<?php
// Under the `u` modifier php compiles with \C turned off -- the escape matches
// one code unit and can split a UTF-8 character -- so such a pattern is a
// compilation failure with php's own wording. Without `u`, \C is one byte.
foreach (['/(.*)\C/u', '/\C/u', '/a\Cb/', '/(.*)\C/'] as $p) {
    $r = @preg_match_all($p, "\u{e0}x", $m);
    echo $p, ' => ', var_export($r, true), ' ', preg_last_error_msg(), ' ', json_encode(array_map('bin2hex', $m[0] ?? [])), "\n";
}
set_error_handler(function ($n, $s) { echo $s, "\n"; return true; });
var_dump(preg_match('/\C/u', 'x'));
var_dump(preg_replace('/x\C/u', '', 'xy'));
--EXPECT--
/(.*)\C/u => false Internal error []
/\C/u => false Internal error []
/a\Cb/ => 0 No error []
/(.*)\C/ => 1 No error ["c3a078"]
preg_match(): Compilation failed: using \C is incompatible with the 'u' modifier at offset 2
bool(false)
preg_replace(): Compilation failed: using \C is incompatible with the 'u' modifier at offset 3
NULL
