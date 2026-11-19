--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: a heading end tag closes whichever heading is open
--DESCRIPTION--
An end tag for h1 to h6 closes the heading open in scope whatever its
number: `<h1>a</h2>b` ends the h1 and puts b after it, with the parse error
for the mismatch. With no heading in scope the end tag is dropped.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<h1>a</h2>b", "<h1><span>a</h2>b", "<h3>a</h6>b", "<h1><h2>a</h1>b", "<div><h1>a</div></h2>b", "<h1><p>a</h2>b", "</h3>x", "<h2><b>a</h4>b"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
  echo str_pad(json_encode($c), 30), substr($h, 34, -14), "  ", implode(' | ', $errs), "\n";
}

--EXPECT--
"<h1>a<\/h2>b"                <body><h1>a</h1>b  unexpected-element-in-open-elements-stack 29-30
"<h1><span>a<\/h2>b"          <body><h1><span>a</span></h1>b  unexpected-element-in-open-elements-stack 35-36
"<h3>a<\/h6>b"                <body><h3>a</h3>b  unexpected-element-in-open-elements-stack 29-30
"<h1><h2>a<\/h1>b"            <body><h1></h1><h2>a</h2>b  unexpected-element-in-open-elements-stack 27-28 | unexpected-element-in-open-elements-stack 33-34
"<div><h1>a<\/div><\/h2>b"    <body><div><h1>a</h1></div>b  unexpected-element-in-open-elements-stack 34-36 | unexpected-closed-token 40-41
"<h1><p>a<\/h2>b"             <body><h1><p>a</p></h1>b  unexpected-element-in-open-elements-stack 32-33
"<\/h3>x"                     <body>x  unexpected-closed-token 24-25
"<h2><b>a<\/h4>b"             <body><h2><b>a</b></h2><b>b</b>  unexpected-element-in-open-elements-stack 32-33
