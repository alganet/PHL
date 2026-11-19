--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports text after the body, in head noscript and in a frameset
--DESCRIPTION--
Text that is not all whitespace raises unexpected-token in the after-body and
after-after-body modes (which then hand it to the body), in head noscript
(after splitting its leading whitespace off into the noscript) and in the
three frameset modes (which keep only the whitespace; a NUL is not
whitespace there). The error is at the column where lexbor's text run
starts and spans its source bytes, less the whitespace noscript split off;
a run the input's end closes raises nothing.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (\S+) in Entity, (line: \d+, column: [\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<body></body>x<p>", "<body></body> x <p>", "<body></body>\n\nxy<p>", "<body></body>&amp;<p>",
          "<body></body>x", "<body></body> \n", "<html></html>x<p>", "<html></html> x<p>",
          "<head><noscript>x<p>", "<head><noscript>  xy<p>", "<head><noscript>x",
          "<frameset>x<!--c-->", "<frameset> x y <!--c-->", "<frameset>x", "<frameset>\0<!--c-->",
          "<frameset></frameset> x <!--c-->", "<frameset></frameset></html> x <!--c-->",
          "<body></body><!--c-->x<p>", "<body></body>x<!--c-->y<p>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
    echo json_encode($c), ": ", json_encode(substr($html, 15)), "\n";
    foreach ($errs as $e) {
        echo "  $e\n";
    }
}

--EXPECT--
"<body><\/body>x<p>": "<html><head><\/head><body>x<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29
"<body><\/body> x <p>": "<html><head><\/head><body> x <p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29-31
"<body><\/body>\n\nxy<p>": "<html><head><\/head><body>\n\nxy<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29-32
"<body><\/body>&amp;<p>": "<html><head><\/head><body>&amp;<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29-33
"<body><\/body>x": "<html><head><\/head><body>x<\/body><\/html>"
"<body><\/body> \n": "<html><head><\/head><body> \n<\/body><\/html>"
"<html><\/html>x<p>": "<html><head><\/head><body>x<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29
"<html><\/html> x<p>": "<html><head><\/head><body> x<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29-30
"<head><noscript>x<p>": "<html><head><noscript><\/noscript><\/head><body>x<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 32
"<head><noscript>  xy<p>": "<html><head><noscript>  <\/noscript><\/head><body>xy<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 32-33
"<head><noscript>x": "<html><head><noscript><\/noscript><\/head><body>x<\/body><\/html>"
"<frameset>x<!--c-->": "<html><head><\/head><frameset><!--c--><\/frameset><\/html>"
  unexpected-token line: 1, column: 26
"<frameset> x y <!--c-->": "<html><head><\/head><frameset>   <!--c--><\/frameset><\/html>"
  unexpected-token line: 1, column: 26-30
"<frameset>x": "<html><head><\/head><frameset><\/frameset><\/html>"
"<frameset>\u0000<!--c-->": "<html><head><\/head><frameset><!--c--><\/frameset><\/html>"
  unexpected-token line: 1, column: 26
"<frameset><\/frameset> x <!--c-->": "<html><head><\/head><frameset><\/frameset>  <!--c--><\/html>"
  unexpected-token line: 1, column: 37-39
"<frameset><\/frameset><\/html> x <!--c-->": "<html><head><\/head><frameset><\/frameset><\/html><!--c-->"
  unexpected-token line: 1, column: 44-46
"<body><\/body><!--c-->x<p>": "<html><head><\/head><body>x<p><\/p><\/body><!--c--><\/html>"
  unexpected-token line: 1, column: 37
"<body><\/body>x<!--c-->y<p>": "<html><head><\/head><body>x<!--c-->y<p><\/p><\/body><\/html>"
  unexpected-token line: 1, column: 29
