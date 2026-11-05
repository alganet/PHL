--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
The int, float and bool validators do not trim a form feed
--FILE--
<?php
// The validators trim " \t\r\v\n" around a value -- and nothing else: a form
// feed is part of the value, so it fails.
$inputs = ["\t\n 17 \r\v", "\f17", "17\f", " \f17", "\v17", "\f2.5", "2.5\f", "\fyes", "yes\f", "\v yes \n"];
foreach ($inputs as $in) {
    echo json_encode($in), ": int ", var_export(filter_var($in, FILTER_VALIDATE_INT), true),
        ", float ", var_export(filter_var($in, FILTER_VALIDATE_FLOAT), true),
        ", bool ", var_export(filter_var($in, FILTER_VALIDATE_BOOL, FILTER_NULL_ON_FAILURE), true), "\n";
}
--EXPECT--
"\t\n 17 \r\u000b": int 17, float 17.0, bool NULL
"\f17": int false, float false, bool NULL
"17\f": int false, float false, bool NULL
" \f17": int false, float false, bool NULL
"\u000b17": int 17, float 17.0, bool NULL
"\f2.5": int false, float false, bool NULL
"2.5\f": int false, float false, bool NULL
"\fyes": int false, float false, bool NULL
"yes\f": int false, float false, bool NULL
"\u000b yes \n": int false, float false, bool true
