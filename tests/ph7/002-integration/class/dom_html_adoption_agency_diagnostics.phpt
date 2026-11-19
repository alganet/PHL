--CREDITS--
SPDX-FileCopyrightText: 2026 Alexandre Gomes Gaigalas <alganet@gmail.com>
SPDX-License-Identifier: BSD-3-Clause
--TEST--
Dom\HTMLDocument reports the adoption agency's parse errors as php's lexbor does
--DESCRIPTION--
A formatting end tag (or a second <a>, or a <nobr> in scope) runs the
adoption agency. Each pass whose formatting element is not the current node
raises unexpected-element-in-open-elements-stack -- up to the eight passes
the algorithm takes -- and one listed but no longer open raises
missing-element-in-open-elements-stack. A second <a> is first
unexpected-element-in-active-formatting-stack, a nested <nobr>
unexpected-element-in-scope. lexbor says nothing of one out of scope.
--FILE--
<?php
$errs = [];
set_error_handler(function ($no, $str) use (&$errs) { if (str_contains($str, 'tree error')) $errs[] = preg_replace('/^.*tree error (\S+) in Entity, line: \d+, column: ([\d-]+).*$/', '$1 $2', $str); return true; });
foreach (["<b><marquee></b>", "<b><object></b>", "<b><marquee><i></b>", "<b>1<p>2</b>", "<b><div><div><div><div><div><div><div><div><div><div></b>", "<a><div><a>", "<a><p><a>", "<a><a><a>", "<b><i><u></b>", "<b><i></i></b>", "<b><i></b>", "<i><b></i></b>", "<nobr><nobr>", "<b><b><b><b>", "<a><span><a>", "<b><p><i></b>", "<b><button></b>", "<b><p></b></p>", "<p><b></p>", "<b><div></b>x"] as $c) {
  $errs = [];
  $h = Dom\HTMLDocument::createFromString("<!doctype html><body>$c")->saveHtml();
  echo str_pad(json_encode($c), 70), implode(' | ', $errs), "\n";
}

--EXPECT--
"<b><marquee><\/b>"                                                   
"<b><object><\/b>"                                                    
"<b><marquee><i><\/b>"                                                
"<b>1<p>2<\/b>"                                                       unexpected-element-in-open-elements-stack 32
"<b><div><div><div><div><div><div><div><div><div><div><\/b>"          unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77 | unexpected-element-in-open-elements-stack 77
"<a><div><a>"                                                         unexpected-element-in-active-formatting-stack 31 | unexpected-element-in-open-elements-stack 31
"<a><p><a>"                                                           unexpected-element-in-active-formatting-stack 29 | unexpected-element-in-open-elements-stack 29
"<a><a><a>"                                                           unexpected-element-in-active-formatting-stack 26 | unexpected-element-in-active-formatting-stack 29
"<b><i><u><\/b>"                                                      unexpected-element-in-open-elements-stack 33
"<b><i><\/i><\/b>"                                                    
"<b><i><\/b>"                                                         unexpected-element-in-open-elements-stack 30
"<i><b><\/i><\/b>"                                                    unexpected-element-in-open-elements-stack 30 | missing-element-in-open-elements-stack 34
"<nobr><nobr>"                                                        unexpected-element-in-scope 29-32
"<b><b><b><b>"                                                        
"<a><span><a>"                                                        unexpected-element-in-active-formatting-stack 32 | unexpected-element-in-open-elements-stack 32
"<b><p><i><\/b>"                                                      unexpected-element-in-open-elements-stack 33 | unexpected-element-in-open-elements-stack 33
"<b><button><\/b>"                                                    unexpected-element-in-open-elements-stack 35
"<b><p><\/b><\/p>"                                                    unexpected-element-in-open-elements-stack 30
"<p><b><\/p>"                                                         unexpected-element-in-open-elements-stack 30
"<b><div><\/b>x"                                                      unexpected-element-in-open-elements-stack 32
