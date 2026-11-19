--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument: <nobr> reconstructs before it asks for a nobr in scope
--DESCRIPTION--
A <nobr> start tag first reconstructs the active formatting elements, so a
nobr a paragraph closed comes back -- and is then the nobr in scope the
adoption agency closes -- before the tag reconstructs again and is inserted.
`<p><nobr><p><nobr>x` leaves an empty reopened nobr beside the new one, not
around it.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) {
    if (str_contains($str, 'tree error')) {
        $errs[] = preg_replace('/^.*tree error (.+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str);
    }
    return true;
});
$cases = ["<p><nobr><p><nobr>x", "<p><nobr>a<p>b<nobr>c", "<nobr><nobr>x", "<nobr>a<div><nobr>b",
          "<b><nobr><p></b><nobr>x", "<p><nobr><b><p><nobr>x", "<table><nobr>a<nobr>b", "<nobr>x<table><nobr>y",
          "<table><tr><td><p><nobr>a<p><nobr>b",
          "<nobr><table><p><nobr>x"];
foreach ($cases as $c) {
    $errs = [];
    $html = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
    echo json_encode($c), "\n  ", substr($html, 34, -14), "\n  ", implode(' | ', $errs), "\n";
}

--EXPECT--
"<p><nobr><p><nobr>x"
  <body><p><nobr></nobr></p><p><nobr></nobr><nobr>x</nobr></p>
  unexpected-element-in-open-elements-stack 32 | unexpected-element-in-scope 35-38
"<p><nobr>a<p>b<nobr>c"
  <body><p><nobr>a</nobr></p><p><nobr>b</nobr><nobr>c</nobr></p>
  unexpected-element-in-open-elements-stack 33 | unexpected-element-in-scope 37-40
"<nobr><nobr>x"
  <body><nobr></nobr><nobr>x</nobr>
  unexpected-element-in-scope 29-32
"<nobr>a<div><nobr>b"
  <body><nobr>a</nobr><div><nobr></nobr><nobr>b</nobr></div>
  unexpected-element-in-scope 35-38 | unexpected-element-in-open-elements-stack 35-38
"<b><nobr><p><\/b><nobr>x"
  <body><b><nobr></nobr></b><nobr></nobr><p><nobr><b></b></nobr><nobr>x</nobr></p>
  unexpected-element-in-open-elements-stack 36 | unexpected-element-in-scope 39-42 | unexpected-element-in-open-elements-stack 39-42
"<p><nobr><b><p><nobr>x"
  <body><p><nobr><b></b></nobr></p><p><nobr><b></b></nobr><b><nobr>x</nobr></b></p>
  unexpected-element-in-open-elements-stack 35 | unexpected-element-in-scope 38-41 | unexpected-element-in-open-elements-stack 38-41
"<table><nobr>a<nobr>b"
  <body><nobr>a</nobr><nobr>b</nobr><table></table>
  unexpected-element-in-scope 37-40
"<nobr>x<table><nobr>y"
  <body><nobr>x<nobr>y</nobr><table></table></nobr>
  
"<table><tr><td><p><nobr>a<p><nobr>b"
  <body><table><tbody><tr><td><p><nobr>a</nobr></p><p><nobr></nobr><nobr>b</nobr></p></td></tr></tbody></table>
  unexpected-element-in-open-elements-stack 48 | unexpected-element-in-scope 51-54
"<nobr><table><p><nobr>x"
  <body><nobr><p><nobr>x</nobr></p><table></table></nobr>
  
