--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports text before any doctype as php's lexbor does
--DESCRIPTION--
Text reaching the initial insertion mode raises unexpected-token-in-initial-mode,
as a tag does. lexbor's text token is one run from the end of the last real
token to the next tag, comment or doctype -- a stray `<` and a dropped `</>`
stay inside it -- so the error sits at the column the run starts and spans its
source bytes less the leading whitespace skipped (counted decoded: `&#32;` is
one). A form feed is not skipped, and a run the input's end closes raises
nothing.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'initial-mode')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, (line: \d+, column: [\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["x<p>", "xy<p>", "  x<p>", "\n\nab<p>", "x\ny<p>", "&amp;x<p>", "&#32;x<p>",
          " &#32; x<p>", "a<>b<p>", "<>x</> <!doctype html>", "</>x<p>", " <>x<p>", "x<!--c-->y",
          "<!--c-->\n  ab<p>", "x<?pi?>", "x<!", "x</1", "x<b", "\fx<p>", "abc<!doctype html>",
          "abcdef", "x<", "x</", "x</>", "<p>", " <p>"];
foreach ($cases as $c) {
    $errs = [];
    Dom\HTMLDocument::createFromString($c);
    echo json_encode($c), ": ", $errs ? implode('; ', $errs) : '-', "\n";
}

--EXPECT--
"x<p>": unexpected-token-in-initial-mode line: 1, column: 1
"xy<p>": unexpected-token-in-initial-mode line: 1, column: 1-2
"  x<p>": unexpected-token-in-initial-mode line: 1, column: 1
"\n\nab<p>": unexpected-token-in-initial-mode line: 1, column: 1-2
"x\ny<p>": unexpected-token-in-initial-mode line: 1, column: 1-3
"&amp;x<p>": unexpected-token-in-initial-mode line: 1, column: 1-6
"&#32;x<p>": unexpected-token-in-initial-mode line: 1, column: 1-5
" &#32; x<p>": unexpected-token-in-initial-mode line: 1, column: 1-5
"a<>b<p>": unexpected-token-in-initial-mode line: 1, column: 1-4
"<>x<\/> <!doctype html>": unexpected-token-in-initial-mode line: 1, column: 1-7
"<\/>x<p>": unexpected-token-in-initial-mode line: 1, column: 1-4
" <>x<p>": unexpected-token-in-initial-mode line: 1, column: 1-3
"x<!--c-->y": unexpected-token-in-initial-mode line: 1, column: 1
"<!--c-->\n  ab<p>": unexpected-token-in-initial-mode line: 1, column: 9-10
"x<?pi?>": unexpected-token-in-initial-mode line: 1, column: 1
"x<!": unexpected-token-in-initial-mode line: 1, column: 1
"x<\/1": unexpected-token-in-initial-mode line: 1, column: 1
"x<b": unexpected-token-in-initial-mode line: 1, column: 1
"\fx<p>": unexpected-token-in-initial-mode line: 1, column: 1-2
"abc<!doctype html>": unexpected-token-in-initial-mode line: 1, column: 1-3
"abcdef": -
"x<": -
"x<\/": -
"x<\/>": -
"<p>": unexpected-token-in-initial-mode line: 1, column: 2
" <p>": unexpected-token-in-initial-mode line: 1, column: 3
