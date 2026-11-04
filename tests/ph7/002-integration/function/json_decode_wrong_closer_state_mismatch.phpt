--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
json_decode names a wrong closer a state mismatch
--FILE--
<?php
// A closer of the wrong kind where a container may close -- `}` ending an
// array, `]` ending an object -- is JSON_ERROR_STATE_MISMATCH, not a syntax
// error; anywhere else (after a comma, an unterminated container) it is still
// JSON_ERROR_SYNTAX. json_validate() and JSON_THROW_ON_ERROR report the same.
foreach (['[1}', '{"a":1]', '[}', '{]', '[[1}]', '{"a":[1}}', '[1,}', '{"a":1,]', '{"a"]', '[1', '[1]]'] as $s) {
    json_decode($s);
    $e = json_last_error();
    $m = json_last_error_msg();
    $v = json_validate($s) ? 'valid' : 'invalid ' . json_last_error();
    try {
        json_decode($s, flags: JSON_THROW_ON_ERROR);
        $t = 'no throw';
    } catch (JsonException $x) {
        $t = $x->getCode() . ' ' . $x->getMessage();
    }
    echo str_pad($s, 11), "$e $m | $v | $t\n";
}
--EXPECT--
[1}        2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
{"a":1]    2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
[}         2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
{]         2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
[[1}]      2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
{"a":[1}}  2 State mismatch (invalid or malformed JSON) | invalid 2 | 2 State mismatch (invalid or malformed JSON)
[1,}       4 Syntax error | invalid 4 | 4 Syntax error
{"a":1,]   4 Syntax error | invalid 4 | 4 Syntax error
{"a"]      4 Syntax error | invalid 4 | 4 Syntax error
[1         4 Syntax error | invalid 4 | 4 Syntax error
[1]]       4 Syntax error | invalid 4 | 4 Syntax error
