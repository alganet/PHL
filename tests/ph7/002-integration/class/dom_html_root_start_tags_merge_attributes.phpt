--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument merges a stray <html> or <body> start tag's attributes
--DESCRIPTION--
An `<html>` start tag past the before-html mode, and a `<body>` start tag in
the body, are handled by the body's rules: an unexpected-token tree error at
the tag's name, and the attributes the open root (or the open body) lacks
are added to it -- the first of a repeated name wins, existing ones stay.
Inside a template only the error is raised; in foreign content `<html>` is
an ordinary element.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    $errs[] = preg_replace('/^.*tree error (\S+) in Entity, (line: \d+, column: [\d-]+).*$/', '$1 $2', $str);
    return true;
});
$cases = ["<p><html a=b>", "<html a=1 a=2><p><html a=3 c=4 c=5>", "<html><html a=b>", "<head><html a=b>",
          "<head><noscript><html a=b>", "<head></head><html a=b>", "<body></body><html a=b>",
          "<body></body></html><html a=b>", "<frameset><html a=b>", "<frameset></frameset><html a=b>",
          "<frameset></frameset></html><html a=b>", "<select><html a=b>", "<table><html a=b>",
          "<head><template><html a=b>", "<body a=1><p><body a=2 b=3>", "<div><body x=y></div>",
          "<table><tr><td><body q=1>", "<body><template><body a=b>", "<svg><html a=b>"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html>$c")->saveHtml();
    echo json_encode($c), ": ", substr($html, 15), "\n";
    foreach ($errs as $e) {
        echo "  $e\n";
    }
}

--EXPECT--
"<p><html a=b>": <html a="b"><head></head><body><p></p></body></html>
  unexpected-token line: 1, column: 20-23
"<html a=1 a=2><p><html a=3 c=4 c=5>": <html a="1" c="4"><head></head><body><p></p></body></html>
  unexpected-token line: 1, column: 34-37
"<html><html a=b>": <html a="b"><head></head><body></body></html>
  unexpected-token line: 1, column: 23-26
"<head><html a=b>": <html a="b"><head></head><body></body></html>
  unexpected-token line: 1, column: 23-26
"<head><noscript><html a=b>": <html a="b"><head><noscript></noscript></head><body></body></html>
  unexpected-token line: 1, column: 33-36
"<head><\/head><html a=b>": <html a="b"><head></head><body></body></html>
  unexpected-token line: 1, column: 30-33
"<body><\/body><html a=b>": <html a="b"><head></head><body></body></html>
  unexpected-token line: 1, column: 30-33
"<body><\/body><\/html><html a=b>": <html a="b"><head></head><body></body></html>
  unexpected-token line: 1, column: 37-40
"<frameset><html a=b>": <html a="b"><head></head><frameset></frameset></html>
  unexpected-token line: 1, column: 27-30
"<frameset><\/frameset><html a=b>": <html a="b"><head></head><frameset></frameset></html>
  unexpected-token line: 1, column: 38-41
"<frameset><\/frameset><\/html><html a=b>": <html a="b"><head></head><frameset></frameset></html>
  unexpected-token line: 1, column: 45-48
"<select><html a=b>": <html a="b"><head></head><body><select></select></body></html>
  unexpected-token line: 1, column: 25-28
"<table><html a=b>": <html a="b"><head></head><body><table></table></body></html>
  unexpected-token line: 1, column: 24-27
"<head><template><html a=b>": <html><head><template></template></head><body></body></html>
  unexpected-token line: 1, column: 33-36
"<body a=1><p><body a=2 b=3>": <html><head></head><body a="1" b="3"><p></p></body></html>
  unexpected-token line: 1, column: 30-33
"<div><body x=y><\/div>": <html><head></head><body x="y"><div></div></body></html>
  unexpected-token line: 1, column: 22-25
"<table><tr><td><body q=1>": <html><head></head><body q="1"><table><tbody><tr><td></td></tr></tbody></table></body></html>
  unexpected-token line: 1, column: 32-35
"<body><template><body a=b>": <html><head></head><body><template></template></body></html>
  unexpected-token line: 1, column: 33-36
"<svg><html a=b>": <html><head></head><body><svg><html a="b"></html></svg></body></html>
